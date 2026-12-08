#define SDL_MAIN_HANDLED
#include "captain/chr_tile.hpp"
#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_input_map.hpp"
#include "captain/classic_agy_match_clock_view.hpp"
#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_campaign.hpp"
#include "captain/classic_host_foundation_runtime.hpp"
#include "captain/classic_host_online_runtime.hpp"
#include "captain/classic_chr_catalog.hpp"
#include "captain/classic_localization.hpp"
#include "captain/classic_original_password.hpp"
#include "captain/classic_pc_first_run_config.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/restart_execution_provider.hpp"
#include "classic_host_audio.hpp"
#include "classic_host_ct2_cinematic.hpp"
#include "classic_host_duel_cutin.hpp"
#include "classic_host_mods.hpp"
#include "classic_host_offline_extras.hpp"
#include "classic_host_story.hpp"
#include "classic_match_playback.hpp"
#include "classic_match_recording.hpp"
#include "match_display_aspect.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4244)
#endif
#include "practice_input_sdl.hpp"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include "sdl_placeholder_draw.hpp"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {
using namespace captain;
using captain::sdl_draw::fill;
using captain::sdl_draw::text;
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
constexpr auto tick_period=std::chrono::milliseconds(50);
constexpr int height=720;
constexpr SDL_Color ink{17,36,48,255}, paper{245,247,235,255}, grass{33,101,70,255};
constexpr SDL_Color home{76,157,227,255}, away{229,89,85,255}, gold{250,206,95,255};
constexpr const char* directions[4]{"Right","Left","Down","Up"};

void advance_tick_deadline(Clock::time_point& next,Clock::time_point now) {
    next+=tick_period;
    // Retain ordinary scheduling jitter, but do not replay a long stall as an
    // unbounded burst of gameplay/replay ticks.
    if(now-next>tick_period*4)next=now+tick_period;
}

struct Options {
    fs::path pack;
    std::optional<fs::path> resume,watch,distance,velocity,record,render,restart_provider,password_content;
    std::optional<fs::path> sprite_pack,chr_rom,audio_pack,story_pack,trigger_pack,save_dir,mod_pack;
    std::optional<std::string> shader,mod_shader,difficulty;
    std::optional<std::uint64_t> replay_sequence;
    std::uint32_t seed=3;
    int width=960;
    ClassicLanguage language=ClassicLanguage::english;
    int display_width=960;
    ClassicCameraMode camera_mode=ClassicCameraMode::fit_pitch;
    bool zero_cli=false;
    bool explicit_lang=false;
    bool explicit_aspect=false;
    bool socd=false;
    bool no_audio=false;
    bool story_preview=false;
    bool frontend=false;
    std::optional<std::uint8_t> frontend_stage;
    bool save_browser=false;
    bool replay_theater=false;
    bool help_card=false;
    bool stats_drawer=false;
    bool mod_browser=false;
    bool tactics_preview=false;
    bool settings_card=false;
    bool settings_gfx_card=false;
    bool duel_preview=false;
    std::optional<ClassicDuelCutInBeatKind> cutin_preview{};
    bool cutin_preview_special=false;
    bool campaign_intro=false;
    bool focus_pause_preview=false;
    bool low_guts_preview=false;
    bool pass_target_preview=false;
    bool period_banner_preview=false;
    bool urgent_clock_preview=false;
    bool goal_flash_preview=false;
    bool muted_preview=false;
    bool stats_compare_preview=false;
    bool keybinds_preview=false;
    bool save_browser_preview=false;
    bool mod_browser_preview=false;
    bool frontend_preview=false;
    bool campaign_bracket_preview=false;
    bool codex_preview=false;
    bool password_preview=false;
    bool set_piece_preview=false;
    bool special_banner_preview=false;
    bool xp_card_preview=false;
    bool match_stats_preview=false;
    bool subs_preview=false;
    bool tactics_card_preview=false;
    bool lineup_preview=false;
    bool action_menu_preview=false;
    bool special_picker_preview=false;
    std::optional<ClassicSetPieceSelectorKind> restart_preview{};
    bool pause_menu_preview=false;
    bool pk_shootout_preview=false;
    bool penalty_scoreboard_preview=false;
    bool story_cutscene_preview=false;
    bool result_xp_preview=false;
    bool boss_moment_preview=false;
    bool perf_hud_preview=false;
    bool debug_overlay_preview=false;
    bool kickoff_preview=false;
    bool sprite_pack_self_check=false;
    bool audio_pack_self_check=false;
    bool chiptune_self_check=false;
    bool mod_pack_self_check=false;
    bool story_self_check=false;
    bool campaign_self_check=false;
    bool dub_self_check=false;
    bool ui_layout_self_check=false;
    bool online_self_check=false;
    bool self_check_all=false;
    bool sp_campaign_self_check=false;
    bool tutorial_self_check=false;
    bool achievements_self_check=false;
    bool sp_menu_self_check=false;
    bool weather_self_check=false;
    bool first_run_self_check=false;
    bool audio_director_self_check=false;
    bool anim_timeline_self_check=false;
    bool preview_sp_level_panel=false;
    bool preview_weather_report=false;
    bool weather_physics_flag=false;
    bool tutorial_flag=false;
    bool achievements_flag=false;
    bool ct2_cinematic=false;
    bool ct2_cinematic_explicit_off=false;
    ClassicCt2SceneKind ct2_preview_scene=ClassicCt2SceneKind::none;
    std::optional<fs::path> dump_live_scene_json{};
    std::optional<fs::path> capture_live_bmp{};
    std::string argv0_utf8{};
    std::optional<StadiumWeatherKind> weather_preview{};
    std::optional<std::string> weather_preset_preview{};
    ClassicFoundationHostConfig foundation{};
    ClassicHostOnlineRuntimeConfig online_cfg{};
};

Options parse(int argc,char** argv) {
    if(argc==1) {
        const auto zdef=resolve_classic_host_zero_cli_defaults(
            (argv!=nullptr && argv[0]!=nullptr) ? argv[0] : "captain-classic-sdl");
        if(zdef.has_playable_pack && !zdef.content_pack_utf8.empty()) {
            Options result;
            result.zero_cli=true;
            result.pack=fs::u8path(zdef.content_pack_utf8);
            if(!zdef.distance_table_utf8.empty())result.distance=fs::u8path(zdef.distance_table_utf8);
            if(!zdef.velocity_table_utf8.empty())result.velocity=fs::u8path(zdef.velocity_table_utf8);
            if(!zdef.save_dir_utf8.empty())result.save_dir=fs::u8path(zdef.save_dir_utf8);
            if(!zdef.mod_pack_utf8.empty()) {
                std::error_code ec;
                const auto mp=fs::u8path(zdef.mod_pack_utf8);
                if(fs::exists(mp,ec))result.mod_pack=mp;
            }
            if(!zdef.shader_preset.empty() && zdef.shader_preset!="crisp_pixel") {
                result.shader=zdef.shader_preset;
            }
            result.language=zdef.language;
            result.no_audio=zdef.audio_muted;
            result.weather_physics_flag=zdef.weather_physics_opt_in;
            result.frontend=true;
            return result;
        }
        throw std::invalid_argument(
            "No content pack found in CAPTAIN_CONTENT_DIR, executable dir, or ../Captain-Majid-analysis.\n"
            "Usage: captain-classic-sdl PACK --first-match --distance FILE --velocity FILE [--seed N]\n"
            "       captain-classic-sdl PACK --resume SAVE [--distance FILE] [--velocity FILE]");
    }
    if(argc<3)throw std::invalid_argument(
        "Usage: captain-classic-sdl PACK --first-match --distance FILE --velocity FILE [--seed N]\n"
        "       captain-classic-sdl PACK --resume SAVE [--distance FILE] [--velocity FILE]\n"
        "       captain-classic-sdl PACK --watch DIRECTORY [--at-sequence N] [--distance FILE] [--velocity FILE]\n"
        "       Optional: --aspect 4:3|16:9 --lang en|ar|ja --password-content FILE --record NEW_DIRECTORY --restart-provider PACK\n"
        "                 --sprite-pack JSON --chr-rom FILE --camera fit|follow --socd --audio-pack PATH --no-audio\n"
        "                 --online-host PORT | --online-join HOST:PORT --online-room CODE | --online-relay HOST:PORT");
    Options result;
    if(argv && argv[0])result.argv0_utf8=argv[0];
    result.pack=fs::u8path(argv[1]);
    int i=3;
    const std::string_view mode=argv[2];
    if(mode=="--resume" && i<argc)result.resume=fs::u8path(argv[i++]);
    else if(mode=="--watch" && i<argc)result.watch=fs::u8path(argv[i++]);
    else if(mode!="--first-match")throw std::invalid_argument("Choose --first-match, --resume SAVE or --watch DIRECTORY");
    bool have_seed=false,have_aspect=false,have_language=false,have_camera=false;
    while(i<argc) {
        {
            bool online_consumed=false;
            std::string online_err;
            if(!classic_host_online_runtime_consume_arg(
                   result.online_cfg,argc,argv,i,online_consumed,online_err)) {
                throw std::invalid_argument(online_err);
            }
            if(online_consumed) {
                ++i;
                continue;
            }
        }
        const std::string option=argv[i++];
        if(option=="--socd" && !result.socd) {
            result.socd=true;
            continue;
        }
        if(option=="--no-audio" && !result.no_audio) {
            result.no_audio=true;
            continue;
        }
        if(option=="--story-preview" && !result.story_preview) {
            result.story_preview=true;
            continue;
        }
        if(option=="--frontend" && !result.frontend) {
            result.frontend=true;
            continue;
        }
        if(option=="--preview-campaign-bracket" && !result.campaign_bracket_preview) {
            result.campaign_bracket_preview=true;
            continue;
        }
        if(option=="--preview-codex" && !result.codex_preview) {
            result.codex_preview=true;
            continue;
        }
        if(option=="--save-browser" && !result.save_browser) {
            result.save_browser=true;
            continue;
        }
        if(option=="--replay-theater" && !result.replay_theater) {
            result.replay_theater=true;
            continue;
        }
        if(option=="--help-card" && !result.help_card) {
            result.help_card=true;
            continue;
        }
        if(option=="--preview-keybinds" && !result.keybinds_preview) {
            result.keybinds_preview=true;
            continue;
        }
        if(option=="--preview-save-browser" && !result.save_browser_preview) {
            result.save_browser_preview=true;
            continue;
        }
        if(option=="--preview-mod-browser" && !result.mod_browser_preview) {
            result.mod_browser_preview=true;
            continue;
        }
        if(option=="--preview-frontend" && !result.frontend_preview) {
            result.frontend_preview=true;
            continue;
        }
        if(option=="--preview-password" && !result.password_preview) {
            result.password_preview=true;
            continue;
        }
        if(option=="--preview-set-piece" && !result.set_piece_preview) {
            result.set_piece_preview=true;
            continue;
        }
        if(option=="--preview-pause-menu" && !result.pause_menu_preview) {
            result.pause_menu_preview=true;
            continue;
        }
        if(option=="--preview-special-banner" && !result.special_banner_preview) {
            result.special_banner_preview=true;
            continue;
        }
        if(option=="--preview-xp-card" && !result.xp_card_preview) {
            result.xp_card_preview=true;
            continue;
        }
        if(option=="--preview-match-stats" && !result.match_stats_preview) {
            result.match_stats_preview=true;
            continue;
        }
        if(option=="--preview-subs" && !result.subs_preview) {
            result.subs_preview=true;
            continue;
        }
        if(option=="--preview-tactics" && !result.tactics_card_preview) {
            result.tactics_card_preview=true;
            continue;
        }
        if(option=="--preview-lineup" && !result.lineup_preview) {
            result.lineup_preview=true;
            continue;
        }
        if(option=="--preview-action-menu" && !result.action_menu_preview) {
            result.action_menu_preview=true;
            continue;
        }
        if(option=="--preview-special-picker" && !result.special_picker_preview) {
            result.special_picker_preview=true;
            continue;
        }
        if(option=="--preview-pk-shootout" && !result.pk_shootout_preview) {
            result.pk_shootout_preview=true;
            continue;
        }
        if(option=="--preview-penalty-scoreboard" && !result.penalty_scoreboard_preview) {
            result.penalty_scoreboard_preview=true;
            continue;
        }
        if(option=="--ct2-cinematic" && !result.ct2_cinematic) {
            result.ct2_cinematic=true;
            result.ct2_cinematic_explicit_off=false;
            continue;
        }
        if((option=="--top-down-pitch" || option=="--no-ct2-cinematic") && !result.ct2_cinematic_explicit_off) {
            result.ct2_cinematic=false;
            result.ct2_cinematic_explicit_off=true;
            result.ct2_preview_scene=ClassicCt2SceneKind::none;
            continue;
        }
        if(option=="--preview-ct2-dribble") {
            result.ct2_cinematic=true;
            result.ct2_preview_scene=ClassicCt2SceneKind::dribble;
            continue;
        }
        if(option=="--preview-ct2-duel") {
            result.ct2_cinematic=true;
            result.ct2_preview_scene=ClassicCt2SceneKind::duel;
            continue;
        }
        if(option=="--preview-ct2-shot-charge") {
            result.ct2_cinematic=true;
            result.ct2_preview_scene=ClassicCt2SceneKind::shot_charge;
            continue;
        }
        if(option=="--preview-ct2-ball-flight") {
            result.ct2_cinematic=true;
            result.ct2_preview_scene=ClassicCt2SceneKind::ball_flight;
            continue;
        }
        if(option=="--preview-ct2-shot" || option=="--preview-ct2-keeper-save") {
            result.ct2_cinematic=true;
            result.ct2_preview_scene=ClassicCt2SceneKind::keeper_save;
            continue;
        }
        if(option=="--preview-ct2-goal") {
            result.ct2_cinematic=true;
            result.ct2_preview_scene=ClassicCt2SceneKind::goal_celebration;
            continue;
        }
        if(option=="--preview-ct2-penalty") {
            result.ct2_cinematic=true;
            result.ct2_preview_scene=ClassicCt2SceneKind::penalty_kick;
            continue;
        }
        if(option=="--preview-ct2-story") {
            result.ct2_cinematic=true;
            result.ct2_preview_scene=ClassicCt2SceneKind::story_cutscene;
            continue;
        }
        if(option=="--preview-story-cutscene" && !result.story_cutscene_preview) {
            result.story_cutscene_preview=true;
            continue;
        }
        if(option=="--preview-result-xp" && !result.result_xp_preview) {
            result.result_xp_preview=true;
            continue;
        }
        if(option=="--stats-drawer" && !result.stats_drawer) {
            result.stats_drawer=true;
            continue;
        }
        if(option=="--mod-browser" && !result.mod_browser) {
            result.mod_browser=true;
            continue;
        }
        if(option=="--tactics-preview" && !result.tactics_preview) {
            result.tactics_preview=true;
            continue;
        }
        if(option=="--settings-card" && !result.settings_card) {
            result.settings_card=true;
            continue;
        }
        if(option=="--settings-gfx-card" && !result.settings_gfx_card) {
            result.settings_card=true;
            result.settings_gfx_card=true;
            continue;
        }
        if(option=="--duel-preview" && !result.duel_preview) {
            result.duel_preview=true;
            continue;
        }
        if(option=="--preview-duel-cutin" && !result.cutin_preview) {
            result.cutin_preview=ClassicDuelCutInBeatKind::shot_windup;
            continue;
        }
        if(option=="--campaign-intro" && !result.campaign_intro) {
            result.campaign_intro=true;
            continue;
        }
        if(option=="--preview-focus-pause" && !result.focus_pause_preview) {
            result.focus_pause_preview=true;
            continue;
        }
        if(option=="--preview-low-guts" && !result.low_guts_preview) {
            result.low_guts_preview=true;
            continue;
        }
        if(option=="--preview-pass-target" && !result.pass_target_preview) {
            result.pass_target_preview=true;
            continue;
        }
        if(option=="--preview-period-banner" && !result.period_banner_preview) {
            result.period_banner_preview=true;
            continue;
        }
        if(option=="--preview-urgent-clock" && !result.urgent_clock_preview) {
            result.urgent_clock_preview=true;
            continue;
        }
        if(option=="--preview-goal-flash" && !result.goal_flash_preview) {
            result.goal_flash_preview=true;
            continue;
        }
        if(option=="--preview-muted" && !result.muted_preview) {
            result.muted_preview=true;
            continue;
        }
        if(option=="--preview-stats-compare" && !result.stats_compare_preview) {
            result.stats_compare_preview=true;
            continue;
        }
        if(option=="--preview-boss-moment" && !result.boss_moment_preview) {
            result.boss_moment_preview=true;
            continue;
        }
        if(option=="--preview-perf-hud" && !result.perf_hud_preview) {
            result.perf_hud_preview=true;
            continue;
        }
        if(option=="--preview-debug-overlay" && !result.debug_overlay_preview) {
            result.debug_overlay_preview=true;
            continue;
        }
        if(option=="--preview-kickoff" && !result.kickoff_preview) {
            result.kickoff_preview=true;
            continue;
        }
        if(option=="--sprite-pack-self-check" && !result.sprite_pack_self_check) {
            result.sprite_pack_self_check=true;
            continue;
        }
        if(option=="--audio-pack-self-check" && !result.audio_pack_self_check) {
            result.audio_pack_self_check=true;
            continue;
        }
        if(option=="--chiptune-self-check" && !result.chiptune_self_check) {
            result.chiptune_self_check=true;
            continue;
        }
        if(option=="--mod-pack-self-check" && !result.mod_pack_self_check) {
            result.mod_pack_self_check=true;
            continue;
        }
        if(option=="--story-self-check" && !result.story_self_check) {
            result.story_self_check=true;
            continue;
        }
        if(option=="--campaign-self-check" && !result.campaign_self_check) {
            result.campaign_self_check=true;
            continue;
        }
        if(option=="--dub-self-check" && !result.dub_self_check) {
            result.dub_self_check=true;
            continue;
        }
        if(option=="--ui-layout-self-check" && !result.ui_layout_self_check) {
            result.ui_layout_self_check=true;
            continue;
        }
        if(option=="--online-self-check" && !result.online_self_check) {
            result.online_self_check=true;
            continue;
        }
        if(option=="--self-check-all" && !result.self_check_all) {
            result.self_check_all=true;
            continue;
        }
        if(option=="--sp-campaign-self-check" && !result.sp_campaign_self_check) {
            result.sp_campaign_self_check=true;
            continue;
        }
        if(option=="--tutorial-self-check" && !result.tutorial_self_check) {
            result.tutorial_self_check=true;
            continue;
        }
        if(option=="--achievements-self-check" && !result.achievements_self_check) {
            result.achievements_self_check=true;
            continue;
        }
        if(option=="--sp-menu-self-check" && !result.sp_menu_self_check) {
            result.sp_menu_self_check=true;
            continue;
        }
        if(option=="--weather-self-check" && !result.weather_self_check) {
            result.weather_self_check=true;
            continue;
        }
        if(option=="--first-run-self-check" && !result.first_run_self_check) {
            result.first_run_self_check=true;
            continue;
        }
        if(option=="--audio-director-self-check" && !result.audio_director_self_check) {
            result.audio_director_self_check=true;
            continue;
        }
        if(option=="--anim-timeline-self-check" && !result.anim_timeline_self_check) {
            result.anim_timeline_self_check=true;
            continue;
        }
        if(option=="--preview-weather-report" && !result.preview_weather_report) {
            result.preview_weather_report=true;
            continue;
        }
        if(option=="--weather-physics" && !result.weather_physics_flag) {
            result.weather_physics_flag=true;
            continue;
        }
        if(option=="--preview-sp-level-panel" && !result.preview_sp_level_panel) {
            result.preview_sp_level_panel=true;
            continue;
        }
        if(option=="--tutorial" && !result.tutorial_flag) {
            result.tutorial_flag=true;
            continue;
        }
        if(option=="--achievements" && !result.achievements_flag) {
            result.achievements_flag=true;
            continue;
        }
        if(option=="--supervisory-port" || option.rfind("--supervisory-port=",0)==0u) {
            std::vector<std::string> ftoks{option};
            if(option=="--supervisory-port") {
                if(i==argc)throw std::invalid_argument("Missing value for "+option);
                ftoks.push_back(argv[i++]);
            }
            std::string ferr;
            if(!parse_classic_foundation_cli_tokens(ftoks,result.foundation,ferr))
                throw std::invalid_argument(ferr);
            continue;
        }
        if(option=="--renderer" || option.rfind("--renderer=",0)==0u) {
            std::vector<std::string> ftoks{option};
            if(option=="--renderer") {
                if(i==argc)throw std::invalid_argument("Missing value for "+option);
                ftoks.push_back(argv[i++]);
            }
            std::string ferr;
            if(!parse_classic_foundation_cli_tokens(ftoks,result.foundation,ferr))
                throw std::invalid_argument(ferr);
            continue;
        }
        if(i==argc)throw std::invalid_argument("Missing value for "+option);
        const std::string_view value=argv[i++];
        if(option=="--distance" && !result.distance)result.distance=fs::u8path(value);
        else if(option=="--velocity" && !result.velocity)result.velocity=fs::u8path(value);
        else if(option=="--restart-provider" && !result.restart_provider)result.restart_provider=fs::u8path(value);
        else if(option=="--password-content" && !result.password_content)result.password_content=fs::u8path(value);
        else if(option=="--sprite-pack" && !result.sprite_pack)result.sprite_pack=fs::u8path(value);
        else if(option=="--chr-rom" && !result.chr_rom)result.chr_rom=fs::u8path(value);
        else if(option=="--audio-pack" && !result.audio_pack)result.audio_pack=fs::u8path(value);
        else if(option=="--story-pack" && !result.story_pack)result.story_pack=fs::u8path(value);
        else if(option=="--trigger-pack" && !result.trigger_pack)result.trigger_pack=fs::u8path(value);
        else if(option=="--save-dir" && !result.save_dir)result.save_dir=fs::u8path(value);
        else if(option=="--mod-pack" && !result.mod_pack)result.mod_pack=fs::u8path(value);
        else if(option=="--shader" && !result.shader)result.shader=std::string(value);
        else if(option=="--mod-shader" && !result.mod_shader)result.mod_shader=std::string(value);
        else if(option=="--difficulty" && !result.difficulty)result.difficulty=std::string(value);
        else if(option=="--preview-cutin-beat" && !result.cutin_preview) {
            ClassicDuelCutInBeatKind beat{};
            bool force_spec=false;
            if(!parse_classic_duel_cutin_beat_option(value,beat,force_spec))
                throw std::invalid_argument("Invalid --preview-cutin-beat value");
            result.cutin_preview=beat;
            result.cutin_preview_special=force_spec;
        }
        else if(option=="--preview-restart" && !result.restart_preview) {
            result.restart_preview=parse_classic_set_piece_preview_option(value);
            if(!result.restart_preview)
                throw std::invalid_argument("Invalid --preview-restart value");
        }
        else if(option=="--preview-weather" && !result.weather_preview) {
            StadiumWeatherKind wk=StadiumWeatherKind::clear;
            if(value=="fog_derby") {
                result.weather_preview=StadiumWeatherKind::dusk_floodlights;
                result.weather_preset_preview=std::string(value);
            } else if(!parse_stadium_weather_kind(value,wk)) {
                throw std::invalid_argument("Invalid --preview-weather value");
            } else {
                result.weather_preview=wk;
                result.weather_preset_preview=std::string(value);
            }
        }
        else if(option=="--frontend-stage" && !result.frontend_stage) {
            std::uint8_t st=0;
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),st);
            if(parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size() || st<1u || st>34u)
                throw std::invalid_argument("Frontend stage must be 1..34");
            result.frontend_stage=st;
        }
        else if(option=="--record" && !result.record)result.record=fs::u8path(value);
        else if(option=="--render-check" && !result.render)result.render=fs::u8path(value);
        else if(option=="--dump-live-scene-json" && !result.dump_live_scene_json)result.dump_live_scene_json=fs::u8path(value);
        else if(option=="--capture-live-bmp" && !result.capture_live_bmp)result.capture_live_bmp=fs::u8path(value);
        else if(option=="--camera" && !have_camera) {
            if(value=="fit")result.camera_mode=ClassicCameraMode::fit_pitch;
            else if(value=="follow")result.camera_mode=ClassicCameraMode::follow_ball;
            else throw std::invalid_argument("Choose --camera fit or follow");
            have_camera=true;
        }
        else if(option=="--lang" && !have_language) {
            const auto parsed_lang=parse_classic_language(value);
            if(!parsed_lang)throw std::invalid_argument("Choose --lang en, ar, or ja");
            result.language=*parsed_lang;
            result.explicit_lang=true;
            have_language=true;
        } else if(option=="--aspect" && !have_aspect) {
            result.width=frame_match_display({960,height},parse_match_display_aspect(value)).width;
            result.explicit_aspect=true;
            have_aspect=true;
        } else if(option=="--at-sequence" && result.watch && !result.replay_sequence) {
            std::uint64_t sequence=0;
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),sequence);
            if(parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size())
                throw std::invalid_argument("Invalid Classic replay sequence");
            result.replay_sequence=sequence;
        } else if(option=="--seed" && !have_seed && !result.resume && !result.watch) {
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result.seed);
            if(parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size() || !result.seed)
                throw std::invalid_argument("Use a seed between 1 and 4294967295");
            have_seed=true;
        } else throw std::invalid_argument("Invalid or repeated option "+option);
    }
    if(mode=="--first-match" && (!result.distance || !result.velocity))
        throw std::invalid_argument("First-match kickoff requires distance and velocity tables");
    if(result.record && result.render)throw std::invalid_argument("Choose a recording or a render check");
    if(result.watch && result.record)throw std::invalid_argument("Classic replay uses the existing recording directory");
    {
        std::string online_err;
        if(!classic_host_online_runtime_finalize(result.online_cfg,online_err)) {
            throw std::invalid_argument(online_err);
        }
    }
    return result;
}

std::string bytes(const fs::path& path) {
    std::ifstream stream(path,std::ios::binary);
    if(!stream)throw std::runtime_error("Cannot open "+path.u8string());
    std::string data{std::istreambuf_iterator<char>(stream),{}};
    if(stream.bad())throw std::runtime_error("Cannot read "+path.u8string());
    return data;
}

enum class ClassicTacticsTab : std::uint8_t {
    formation_defense = 0,
    outfield_swap = 1,
    substitution = 2,
    match_stats = 3
};

struct ClassicTacticsUiState {
    ClassicTacticsTab tab=ClassicTacticsTab::formation_defense;
    std::uint8_t formation=0;
    std::uint8_t defense_tactic=0;
    std::uint8_t cursor_slot=1;
    std::optional<std::uint8_t> swap_first_slot{};
    std::size_t bench_cursor=0;
    bool selecting_bench=true;
    std::string status_error;
    std::wstring status_feedback;
};

enum class ClassicPasswordOverlayMode : std::uint8_t {
    hidden = 0,
    display = 1,
    entry = 2
};

struct ClassicPasswordUiState {
    ClassicPasswordOverlayMode mode=ClassicPasswordOverlayMode::hidden;
    ClassicOriginalPasswordKeyboard keyboard{};
    ClassicOriginalPasswordSymbols encoded_symbols{};
    bool has_encoded_password=false;
    bool entry_touched=false;
    std::optional<bool> last_apply_accepted{};
    std::string status_text;
};

struct Match {
    struct PresentedPlaceholder {
        FieldSessionPhase phase;
        std::uint64_t sequence;
    };
    MatchContent content;
    MatchContentIdentity identity;
    MatchRuntimeState state;
    std::optional<ClassicMatchPlayback> playback;
    std::optional<PresentedPlaceholder> presented_placeholder;
    std::optional<ClassicOriginalPasswordContent> password_content;
    ClassicLanguage language=ClassicLanguage::english;
    int display_width=960;
    ClassicMatchFlowState flow{};
    ClassicMatchStats stats{};
    std::uint8_t seen_story_cutscene=0;
    ClassicBenchState bench{};
    ClassicTacticsUiState tactics_ui{};
    bool tactics_overlay=false;
    ClassicOriginalCampaignContinueState campaign_continue{};
    ClassicPasswordUiState password_ui{};
    mutable std::optional<ClassicSpritePackRenderer> sprite_renderer{};
    std::optional<std::filesystem::path> sprite_pack_path{};
    ClassicCameraMode camera_mode=ClassicCameraMode::fit_pitch;
    mutable std::uint16_t smoothed_follow_x_8_8=static_cast<std::uint16_t>(128u<<8u);
    mutable bool has_smoothed_follow_x=false;
    mutable ClassicRgbaSurface sprite_surface{};
    std::uint8_t sprite_anim_tick=0;
    ClassicInputMap input_map{};
    std::vector<std::uint16_t> keys_down{};
    ClientButtons kb_buttons{};
    std::uint8_t kb_combined_held=0;
    bool socd=false;
    bool debug_overlay=false;
    bool perf_hud_visible=false;
    bool preview_special_picker=false;
    bool preview_pause_menu=false;
    bool preview_result_xp=false;
    bool preview_kickoff=false;
    bool preview_penalty_scoreboard=false;
    bool ct2_cinematic_enabled=false;
    ClassicCt2SceneKind ct2_preview_scene=ClassicCt2SceneKind::none;
    ClassicUserConfig user_config{make_default_classic_user_config()};
    std::filesystem::path user_config_path{};
    ClassicLocalGraphicsSources local_graphics_sources{};
    ClassicLoadedGraphicsStatus graphics_status{};
    std::size_t settings_page{0u};
    std::size_t settings_gfx_cursor{0u};
    ClassicCt2ActiveBeat ct2_beat{};
    std::string preview_weather_id{};
    bool codex_open=false;
    std::uint8_t pause_menu_cursor=0u;
    ClassicSetPieceSelectorKind preview_restart_kind=ClassicSetPieceSelectorKind::none;
    mutable ClassicHostStoryController story{};
    ClassicDuelCutInPresenter duel_cutin{};
    ClassicHostOfflineExtras extras{};
    ClassicHostModManager mod_manager{};
    mutable ClassicHostFoundationRuntime foundation{};
    std::optional<ClassicModHookResult> mod_hook_banner{};
    unsigned mod_banner_ticks=0u;
    ClassicAudioMixer audio_mixer{};
    ClassicHostAudioEngine host_audio{};
    ClassicAudioEventRouter audio_router{};
    std::unique_ptr<ClassicHostOnlineRuntime> online_runtime{};
    ClassicHostSpRuntime sp_runtime{};
    std::uint32_t live_frame_index=0u;
    bool no_audio=false;
    bool weather_preview_active=false;
    bool preview_weather_report=false;

    const MatchRuntimeState& view_state() const { return playback ? playback->state() : state; }
};

void sync_tactics_ui_from_session(Match& match) {
    const auto& field=match.view_state().session.current.field;
    match.tactics_ui.formation=field.teams[0].formation<4u ? field.teams[0].formation : std::uint8_t{0};
    match.tactics_ui.defense_tactic=field.teams[0].defense_tactic<3u ? field.teams[0].defense_tactic : std::uint8_t{0};
    match.tactics_ui.status_error.clear();
}

void sync_campaign_continue_from_match(Match& match) {
    const auto& session=match.view_state().session;
    const auto& field=session.current.field;
    std::uint8_t stage=match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0};
    if(session.experience && session.experience->opponent_stage<34u)
        stage=session.experience->opponent_stage;
    std::uint8_t act=session.experience && session.experience->campaign<3u ? session.experience->campaign : std::uint8_t{0};
    if(match.content.data && match.content.data->classic_progression)
        act=match.content.data->classic_progression->campaign_by_stage[stage];

    auto& cc=match.campaign_continue;
    cc.campaign.current_stage=stage;
    cc.campaign.completed=false;
    cc.flags448=static_cast<std::uint8_t>(cc.campaign.retries & 1u);
    cc.campaign_act=act;
    cc.opponent_team=static_cast<std::uint8_t>(stage+3u);
    cc.home_formation=field.teams[0].formation;
    if(session.experience)cc.campaign.campaign_xp[act]=session.experience->totals;
    for(std::size_t idx=0;idx<11u;++idx) {
        cc.home_players[idx]={field.roster[idx].type,field.roster[idx].level};
        if(field.roster[idx].type>=1u && field.roster[idx].type<35u)
            cc.campaign.player_levels[field.roster[idx].type]=field.roster[idx].level;
    }
    for(std::size_t idx=0;idx<kClassicBenchSlotCount;++idx) {
        const auto& slot=match.bench.slots[idx];
        cc.reserve_players[idx]={slot.type,slot.level};
        if(stage>=16u && slot.type>=1u && slot.type<35u)
            cc.campaign.player_levels[slot.type]=slot.level;
    }
}

void sync_bench_from_continue_state(Match& match) {
    const auto& cc=match.campaign_continue;
    match.bench=ClassicBenchState{};
    match.bench.campaign=cc.campaign_act;
    if(cc.campaign.current_stage>=16u) {
        for(std::size_t idx=0;idx<kClassicBenchSlotCount;++idx)
            match.bench.slots[idx]={cc.reserve_players[idx].type,cc.reserve_players[idx].level,0u};
        if(match.content.data && match.content.data->world_step) {
            match.bench=initialize_classic_bench_stamina(
                match.bench,cc.misugi44d,
                match.content.data->field_players,match.content.data->goalkeepers,
                *match.content.data->world_step);
        }
    }
    match.tactics_ui.formation=cc.home_formation;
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
    switch(extras.difficulty().id) {
    case agy::DifficultyProfileId::story: input.difficulty=ClassicDifficulty::story; break;
    case agy::DifficultyProfileId::hard: input.difficulty=ClassicDifficulty::hard; break;
    case agy::DifficultyProfileId::custom: input.difficulty=ClassicDifficulty::story; break;
    case agy::DifficultyProfileId::original:
    default: input.difficulty=ClassicDifficulty::original; break;
    }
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

std::optional<ClassicModHookResult> fire_classic_mod_hook(Match& match,agy::ScriptHook hook,std::uint8_t period) {
    if(!match.mod_manager.has_scripts())return std::nullopt;
    auto res=match.mod_manager.run_match_hook(hook,make_classic_mod_hook_input(match.state,match.extras,period));
    if(res.executed && res.has_notification) {
        match.mod_hook_banner=res;
        match.mod_banner_ticks=240u;
    }
    return res;
}

void apply_non_original_halftime_recovery(
    Match& match,const MatchRuntimeState& previous,MatchRuntimeState& next,std::uint8_t period) {
    if(match.extras.difficulty().id==agy::DifficultyProfileId::original || !match.content.data || !match.content.data->world_step)return;
    if(period!=1u && period!=2u)return;
    auto probe=next.session.current.field;
    for(std::size_t i=0;i<11u;++i)probe.roster[i].stamina=30000u;
    const auto max_field=restore_period_stamina(
        probe,period,match.content.data->field_players,match.content.data->goalkeepers,*match.content.data->world_step);
    for(std::size_t i=0;i<11u;++i) {
        const bool fragile=next.session.current.field.roster[i].type==32u;
        next.session.current.field.roster[i].stamina=match.mod_manager.compute_halftime_stamina_recovery(
            previous.session.current.field.roster[i].stamina,
            max_field.roster[i].stamina,
            match.extras.difficulty(),
            fragile,
            period);
    }
}

void apply_non_original_stamina_drain_scale(
    const ClassicHostOfflineExtras& extras,const ClassicModHookResult& res,const MatchRuntimeState& previous,MatchRuntimeState& next) {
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

void step_classic_mod_hooks_and_curves(Match& match,const MatchRuntimeState& previous) {
    const std::uint8_t prev_period=classic_period_number(previous,match.flow);
    const std::uint8_t next_period=classic_period_number(match.state,match.flow);
    const bool entered_interval_stamina=
        previous.session.phase!=FieldSessionPhase::observed_interval_stamina &&
        match.state.session.phase==FieldSessionPhase::observed_interval_stamina;
    if(entered_interval_stamina) {
        (void)fire_classic_mod_hook(match,agy::ScriptHook::on_halftime,prev_period);
        apply_non_original_halftime_recovery(match,previous,match.state,prev_period);
    }
    const std::uint8_t prev_home=previous.session.score ? previous.session.score->left_goals : std::uint8_t{0};
    const std::uint8_t prev_away=previous.session.score ? previous.session.score->right_goals : std::uint8_t{0};
    const std::uint8_t next_home=match.state.session.score ? match.state.session.score->left_goals : std::uint8_t{0};
    const std::uint8_t next_away=match.state.session.score ? match.state.session.score->right_goals : std::uint8_t{0};
    if(next_home>prev_home || next_away>prev_away) {
        (void)fire_classic_mod_hook(match,agy::ScriptHook::on_goal,next_period);
    }
    const bool kickoff_transition=
        previous.session.phase!=match.state.session.phase &&
        (match.state.session.phase==FieldSessionPhase::kickoff_control_pending ||
         ((previous.session.phase==FieldSessionPhase::goal_kickoff_pending ||
           previous.session.phase==FieldSessionPhase::observed_interval_restart) &&
          match.state.session.phase==FieldSessionPhase::player_control));
    if(kickoff_transition) {
        (void)fire_classic_mod_hook(match,agy::ScriptHook::on_kickoff,next_period);
    }
    const auto actor=match.state.session.current.field.ball_owner;
    if(actor<22u && match.state.session.current.field.roster[actor].stamina<previous.session.current.field.roster[actor].stamina) {
        if(const auto res=fire_classic_mod_hook(match,agy::ScriptHook::on_stamina_tick,next_period)) {
            apply_non_original_stamina_drain_scale(match.extras,*res,previous,match.state);
        }
    }
}

void sync_telemetry_on_load(Match& match) {
    match.flow=ClassicMatchFlowState{};
    match.stats=ClassicMatchStats{};
    match.seen_story_cutscene=0;
    match.tactics_overlay=false;
    match.password_ui=ClassicPasswordUiState{};
    match.extras.clear_goal_log();
    sync_tactics_ui_from_session(match);
    sync_classic_match_flow(match.view_state(),match.flow);
    match.bench=ClassicBenchState{};
    match.bench.campaign=match.flow.original.stage>=16u ? std::uint8_t{2} : std::uint8_t{0};
    if(match.content.data && match.content.data->classic_progression && match.flow.original.stage<34u)
        match.bench.campaign=match.content.data->classic_progression->campaign_by_stage[match.flow.original.stage];
    if(match.content.data && match.content.data->classic_fixtures && match.flow.original.stage>=16u && match.flow.original.stage<34u) {
        const auto home_types=setup_classic_fixture_home_types(
            ClassicFixtureHomeTypes{},match.flow.original.stage,std::nullopt,*match.content.data->classic_fixtures,true);
        const auto& roster=match.view_state().session.current.field.roster;
        for(std::size_t idx=0;idx<kClassicBenchSlotCount;++idx)
            match.bench.slots[idx]={home_types.reserve_types[idx],roster[0].level,0u};
        if(match.content.data->world_step) {
            match.bench=initialize_classic_bench_stamina(
                match.bench,match.campaign_continue.misugi44d,
                match.content.data->field_players,match.content.data->goalkeepers,
                *match.content.data->world_step);
        }
    }
    sync_campaign_continue_from_match(match);
}

std::uint8_t resolve_classic_sdl_story_stage1(const Match& match) noexcept {
    if(match.state.session.experience && match.state.session.experience->opponent_stage<34u) {
        return static_cast<std::uint8_t>(match.state.session.experience->opponent_stage+1u);
    }
    if(match.extras.selected_campaign_stage()<34u) {
        return static_cast<std::uint8_t>(match.extras.selected_campaign_stage()+1u);
    }
    return 1u;
}

fs::path classic_sdl_cmsf_sidecar(const fs::path& match_file) {
    fs::path out=match_file;
    out.replace_extension(".cmsf");
    return out;
}

fs::path classic_sdl_slot_cmsf(const Match& match,std::size_t slot) {
    return *match.extras.save_directory()/("slot_"+std::to_string(slot)+".cmsf");
}

void save_classic_sdl_slot_cmsf(const Match& match,std::size_t slot) {
    if(!match.extras.has_save_directory())return;
    const auto p=classic_sdl_slot_cmsf(match,slot);
    if(match.story.story_flow().current_stage()!=0u) {
        (void)match.story.save_story_flow_snapshot_file(p);
    } else {
        std::error_code ec;
        fs::remove(p,ec);
    }
}

void load_classic_sdl_slot_cmsf(Match& match,std::size_t slot) {
    if(!match.extras.has_save_directory())return;
    const auto p=classic_sdl_slot_cmsf(match,slot);
    std::error_code ec;
    if(fs::exists(p,ec)) {
        (void)match.story.load_story_flow_snapshot_file(p);
    } else {
        match.story.reset_story_flow();
    }
}

void sync_classic_sdl_choreo_replay_theater(Match& match) {
    const auto& rt=match.extras.replay_theater();
    if(rt.active()) {
        match.host_audio.set_live_paused(!rt.is_playing());
        match.host_audio.set_live_scrub_mode(
            !rt.is_playing() ? ClassicReplayScrubMode::pause_scrub
                : (rt.speed()<agy::ReplayPlaybackSpeed::normal_1x
                    ? ClassicReplayScrubMode::slow_mo
                    : ClassicReplayScrubMode::normal));
        const auto cur=rt.current_frame();
        const auto& br=match.duel_cutin.choreo_bridge();
        if(br.latest_tick()>0u && cur>=br.anchor_tick() && cur<=br.latest_tick()) {
            (void)match.duel_cutin.seek_choreo_replay_frame(cur);
            return;
        }
        if(const auto* st=rt.displayed_state()) {
            match.duel_cutin.sync_choreo_from_state(*st,match.language);
        }
        return;
    }
    match.host_audio.set_live_paused(false);
    match.host_audio.set_live_scrub_mode(ClassicReplayScrubMode::normal);
    match.duel_cutin.sync_choreo_from_state(match.state,match.language);
}

bool open_classic_password_display(Match& match,std::array<std::uint8_t,2> entropy_e1_e2);
void open_classic_password_entry(Match& match);
void init_classic_sdl_foundation(Match& match,const Options& options);

void sync_classic_sdl_sp_settings(Match& match,bool persist) {
    match.sp_runtime.set_language(match.language);
    match.sp_runtime.set_difficulty(match.extras.difficulty().id);
    const std::uint8_t master_pct=static_cast<std::uint8_t>(
        (match.sp_runtime.status_snapshot().audio_master_gain_q12*100u+2048u)/4096u);
    const auto& as=match.extras.audio_settings();
    match.sp_runtime.set_audio_director_volumes(
        master_pct,static_cast<std::uint8_t>(as.sfx_volume_percent),100u,as.muted);
    if(persist && !match.extras.render_check_active() && match.extras.has_save_directory()) {
        (void)match.sp_runtime.sync_runtime_to_user_config(true);
    }
}

bool persist_classic_sdl_user_config(Match& match) {
    if(match.user_config_path.empty())return false;
    match.user_config.language=match.language;
    match.user_config.aspect_mode=(match.display_width>1000)
        ? ClassicAspectMode::aspect_16_9 : ClassicAspectMode::aspect_4_3;
    match.user_config.shader_preset=match.extras.shader().name;
    const auto& as=match.extras.audio_settings();
    match.user_config.bgm_volume=clamp_classic_audio_volume(as.bgm_volume_percent);
    match.user_config.sfx_volume=clamp_classic_audio_volume(as.sfx_volume_percent);
    match.user_config.muted=as.muted;
    clamp_classic_user_config(match.user_config);
    if(save_classic_user_config_atomic(match.user_config_path,match.user_config)!=ClassicUserConfigError::ok) {
        return false;
    }
    (void)match.sp_runtime.load_or_fallback_user_config(match.user_config_path);
    return true;
}

void reload_classic_sdl_graphics_from_config(Match& match,const Options* opt=nullptr) {
    const auto env=capture_host_pc_discovery_environment(
        (opt && !opt->argv0_utf8.empty()) ? opt->argv0_utf8.c_str() : "captain-classic-sdl");
    ClassicGraphicsSourceOverrides cli_ov{};
    if(opt) {
        cli_ov.chr_rom_path=opt->chr_rom;
        cli_ov.texture_pack_path=opt->sprite_pack;
    }
    match.local_graphics_sources=discover_local_classic_graphics_sources(env,&match.user_config,cli_ov);
    match.sprite_renderer.reset();
    match.sprite_pack_path.reset();
    if(opt && opt->mod_pack) {
        match.mod_manager.load_mod_pack(*opt->mod_pack,match.story,match.audio_mixer,match.extras,match.sprite_renderer);
        attach_classic_mod_sprite_companion(*opt->mod_pack,match.sprite_renderer,match.sprite_pack_path,false);
    }
    const std::uint8_t stg0=match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0u};
    const std::uint8_t away_id=static_cast<std::uint8_t>((static_cast<unsigned>(stg0)+3u)%classic_team_kit_count);
    if(match.local_graphics_sources.has_texture_pack() || match.local_graphics_sources.has_chr_rom()) {
        (void)apply_local_classic_graphics_sources(
            match.local_graphics_sources,
            match.sprite_renderer,
            match.sprite_pack_path,
            0u,
            away_id,
            &match.graphics_status);
    } else {
        match.graphics_status=ClassicLoadedGraphicsStatus{};
    }
}

ClassicLiveSceneSnapshotJsonOptions build_classic_sdl_snapshot_json_opts(const Match& match) {
    const auto& state=match.view_state();
    const ClassicCt2SceneKind scene=resolve_classic_ct2_scene(
        state,match.ct2_preview_scene,match.ct2_cinematic_enabled,match.story.active());
    ClassicLiveSceneSnapshotJsonOptions jopts{};
    jopts.scene=(scene==ClassicCt2SceneKind::none) ? ClassicCt2SceneKind::dribble : scene;
    jopts.stage0=match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0u};
    if(state.session.experience && state.session.experience->opponent_stage<34u) {
        jopts.stage0=state.session.experience->opponent_stage;
    }
    jopts.ct2_split_view=match.ct2_cinematic_enabled || match.ct2_preview_scene!=ClassicCt2SceneKind::none;
    jopts.story_active=match.story.active();
    jopts.anim_tick=match.sprite_anim_tick;
    jopts.camera_mode=match.camera_mode;
    const auto ball=match_ball_view(state);
    jopts.camera_focus_x_8_8=match.has_smoothed_follow_x
        ? match.smoothed_follow_x_8_8
        : static_cast<std::uint16_t>(static_cast<std::uint16_t>(ball.x)<<8u);
    jopts.language=match.language;
    jopts.chr_rom_path=match.local_graphics_sources.chr_rom_path.u8string();
    jopts.texture_pack_dir=match.local_graphics_sources.texture_pack_dir.u8string();
    return jopts;
}

bool pick_classic_sdl_graphics_path(bool pick_rom,const Match& match,std::filesystem::path& out_path) noexcept {
#ifdef _WIN32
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
#endif
    std::filesystem::path cand;
    const auto found=discover_local_classic_graphics_sources(
        capture_host_pc_discovery_environment("captain-classic-sdl"));
    if(pick_rom && found.has_chr_rom())cand=found.chr_rom_path;
    else if(!pick_rom && found.has_texture_pack())cand=found.texture_pack_dir;
    if(cand.empty()) {
        return false;
    }
    const auto& cur=pick_rom ? match.local_graphics_sources.chr_rom_path : match.local_graphics_sources.texture_pack_dir;
    if(cand==cur)return false;
    out_path=std::move(cand);
    return true;
}

inline void append_wide_from_utf8_lossy(std::wstring& out,std::string_view utf8) {
    out.reserve(out.size()+utf8.size());
    for(const unsigned char ch:utf8) {
        out.push_back(ch<128u ? static_cast<wchar_t>(ch) : L'?');
    }
}

bool handle_classic_sdl_settings_gfx_action(Match& match,int action) {
    // action: -1 = prev/left, +1 = next/right, 0 = confirm/pick, 2 = clear selected
    auto& scard=match.extras.mutable_settings_card();
    const std::uint8_t row=match.settings_gfx_cursor;
    bool changed=false;
    if(row==0u) {
        if(action!=2) {
            match.user_config.ct2_split_view_default=!match.user_config.ct2_split_view_default;
            match.ct2_cinematic_enabled=match.user_config.ct2_split_view_default;
            if(!match.ct2_cinematic_enabled)match.ct2_beat.reset();
            scard.set_status_message(std::wstring(match.user_config.ct2_split_view_default
                ? classic_ct2_pick(match.language,L"CT2 Split View default enabled",L"\u062A\u0645 \u062A\u0641\u0639\u064A\u0644 \u0639\u0631\u0636 CT2 \u0627\u0644\u0627\u0641\u062A\u0631\u0627\u0636\u064A",L"CT2\u5206\u5272\u30C7\u30D5\u30A9\u30EB\u30C8\u6709\u52B9")
                : classic_ct2_pick(match.language,L"Top-Down Pitch default enabled",L"\u062A\u0645 \u062A\u0641\u0639\u064A\u0644 \u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u0639\u0644\u0648\u064A \u0627\u0644\u0627\u0641\u062A\u0631\u0627\u0636\u064A",L"\u4FEF\u77B0\u30D4\u30C3\u30C1\u30C7\u30D5\u30A9\u30EB\u30C8\u6709\u52B9")));
            changed=true;
        }
    } else if(row==1u || row==2u) {
        const bool is_rom=(row==2u);
        std::optional<std::string>& target=is_rom ? match.user_config.chr_rom_path : match.user_config.texture_pack_path;
        if(action==2) {
            target.reset();
            scard.set_status_message(std::wstring(classic_ct2_pick(match.language,L"Cleared explicit path; auto-discovery active",L"\u062A\u0645 \u0645\u0633\u062D \u0627\u0644\u0645\u0633\u0627\u0631 \u0648\u062A\u0641\u0639\u064A\u0644 \u0627\u0644\u0627\u0643\u062A\u0634\u0627\u0641 \u0627\u0644\u062A\u0644\u0642\u0627\u0626\u064A",L"\u30D1\u30B9\u3092\u30AF\u30EA\u30A2\u3057\u81EA\u52D5\u691C\u51FA\u306B\u5207\u66FF")));
            changed=true;
        } else if(action==0) {
            std::filesystem::path picked;
            if(pick_classic_sdl_graphics_path(is_rom,match,picked)) {
                target=picked.u8string();
                std::wstring smsg(classic_ct2_pick(match.language,L"Selected: ",L"\u062A\u0645 \u0627\u062E\u062A\u064A\u0627\u0631: ",L"\u9078\u629E: "));
                append_wide_from_utf8_lossy(smsg,picked.filename().u8string());
                scard.set_status_message(std::move(smsg));
                changed=true;
            }
        } else {
            std::filesystem::path cand;
            const auto found=discover_local_classic_graphics_sources(
                capture_host_pc_discovery_environment("captain-classic-sdl"));
            if(is_rom && found.has_chr_rom())cand=found.chr_rom_path;
            else if(!is_rom && found.has_texture_pack())cand=found.texture_pack_dir;
            if(!cand.empty()) {
                const std::string cand_u8=cand.u8string();
                if(target && *target==cand_u8) {
                    target.reset();
                } else {
                    target=cand_u8;
                }
                std::wstring smsg;
                if(!target || target->empty()) {
                    smsg.assign(classic_ct2_pick(match.language,L"Path set to auto",L"\u062A\u0645 \u0636\u0628\u0637 \u0627\u0644\u0645\u0633\u0627\u0631 \u062A\u0644\u0642\u0627\u0626\u064A\u0627\u064B",L"\u81EA\u52D5\u691C\u51FA\u306B\u8A2D\u5B9A"));
                } else {
                    append_wide_from_utf8_lossy(smsg,cand.filename().u8string());
                }
                scard.set_status_message(std::move(smsg));
                changed=true;
            }
        }
    } else if(row==3u && action!=2) {
        match.user_config.texture_pack_path.reset();
        match.user_config.chr_rom_path.reset();
        match.user_config.ct2_split_view_default=true;
        match.ct2_cinematic_enabled=true;
        scard.set_status_message(std::wstring(classic_ct2_pick(match.language,L"Reset graphics paths & CT2 view to auto",L"\u062A\u0645\u062A \u0625\u0639\u0627\u062F\u0629 \u0636\u0628\u0637 \u0627\u0644\u0631\u0633\u0648\u0645 \u0648\u0639\u0631\u0636 CT2 \u062A\u0644\u0642\u0627\u0626\u064A\u0627\u064B",L"\u753B\u50CF\u30D1\u30B9\u3068CT2\u8868\u793A\u3092\u81EA\u52D5\u306B\u30EA\u30BB\u30C3\u30C8")));
        changed=true;
    }
    if(changed) {
        (void)persist_classic_sdl_user_config(match);
        reload_classic_sdl_graphics_from_config(match,nullptr);
    }
    return changed;
}

void cycle_classic_sdl_language(Match& match) {
    match.language=static_cast<ClassicLanguage>((static_cast<unsigned>(match.language)+1u)%3u);
    sync_classic_sdl_sp_settings(match,true);
}

void load(Match& match,const Options& options) {
    // Presentation is window-local evidence, never restored from a save.
    match.presented_placeholder.reset();
    match.language=options.language;
    match.display_width=options.width;
    match.camera_mode=options.camera_mode;
    match.socd=options.socd;
    match.input_map=rebind_classic_input(default_classic_keyboard_map(),ClassicPadButton::a,0xFFu);
    match.input_map=rebind_classic_input(match.input_map,ClassicPadButton::b,'X');
    match.input_map=rebind_classic_input(match.input_map,ClassicPadButton::a,'Z');
    match.input_map.neutralize_opposite_directions=options.socd;
    validate_classic_input_map(match.input_map);
    match.no_audio=options.no_audio || options.render.has_value();
    match.audio_mixer.set_headless_silent(match.no_audio);
    match.host_audio.set_live_chiptune_enabled(!match.no_audio);
    match.host_audio.synth().set_sample_rate(match.audio_mixer.sample_rate());
    if(options.audio_pack) {
        if(fs::is_directory(*options.audio_pack))match.audio_mixer.load_audio_pack_from_directory(*options.audio_pack);
        else match.audio_mixer.load_audio_pack(*options.audio_pack);
    }
    if(options.story_pack)match.story.load_story_pack(*options.story_pack);
    if(options.trigger_pack)match.story.load_trigger_pack(*options.trigger_pack);
    if(options.shader && !match.extras.set_shader_by_name(*options.shader))
        throw std::invalid_argument("Unsupported --shader preset");
    if(options.difficulty && !match.extras.set_difficulty_by_name(*options.difficulty))
        throw std::invalid_argument("Unsupported --difficulty profile");
    if(options.save_dir)match.extras.configure_save_directory(*options.save_dir);
    match.extras.audio_settings().apply_to_audio_mixer(match.audio_mixer);
    match.extras.custom_keybinds().apply_to_input_map(match.input_map);
    {
        std::error_code ec;
        match.sp_runtime.initialize(
            match.extras.has_save_directory() ? match.extras.save_directory() : std::optional<fs::path>{},
            fs::current_path(ec),match.language,match.extras.difficulty().id);
    }
    if((options.zero_cli || match.extras.has_save_directory()) &&
       !options.render && !options.self_check_all) {
        if(match.sp_runtime.load_or_fallback_user_config()) {
            const auto ucfg=match.sp_runtime.user_config_snapshot();
            if(!options.explicit_lang)match.language=ucfg.language;
            if(!options.explicit_aspect) {
                match.display_width=(ucfg.aspect_mode==ClassicAspectMode::aspect_16_9) ? 1280 : 960;
            }
            if(!options.shader && !ucfg.shader_preset.empty()) {
                (void)match.extras.set_shader_by_name(ucfg.shader_preset);
            }
            if(!options.no_audio) {
                auto& as=match.extras.mutable_audio_settings();
                as.bgm_volume_percent=ucfg.bgm_volume;
                as.sfx_volume_percent=ucfg.sfx_volume;
                as.muted=ucfg.muted;
                as.apply_to_audio_mixer(match.audio_mixer);
            }
        }
    }
    match.sp_runtime.set_audio_director_headless_silent(
        match.no_audio || options.self_check_all || options.audio_director_self_check);
    if(options.weather_physics_flag) {
        match.sp_runtime.set_weather_physics_enabled(true);
    }
    sync_classic_sdl_sp_settings(match,false);
    if(options.frontend_stage) {
        match.extras.set_selected_campaign_stage(static_cast<std::uint8_t>(*options.frontend_stage-1u));
    }
    match.sprite_renderer.reset();
    match.sprite_pack_path.reset();
    if(options.mod_pack) {
        match.mod_manager.load_mod_pack(*options.mod_pack,match.story,match.audio_mixer,match.extras,match.sprite_renderer);
        attach_classic_mod_sprite_companion(*options.mod_pack,match.sprite_renderer,match.sprite_pack_path,false);
    }
    if(options.frontend || options.frontend_preview || options.campaign_bracket_preview || options.codex_preview) {
        match.extras.enable_frontend_shell(match.language);
        if(options.campaign_bracket_preview || options.codex_preview) {
            (void)match.extras.handle_frontend_input(agy::NavInput::Confirm,match.language);
        }
        match.codex_open=options.codex_preview;
    }
    if(options.sprite_pack || options.chr_rom) {
        if(!match.sprite_renderer)match.sprite_renderer.emplace();
        if(options.sprite_pack) {
            match.sprite_pack_path=*options.sprite_pack;
            match.sprite_renderer->load_manifest_file(*options.sprite_pack);
        }
        if(options.chr_rom) {
            const auto raw=bytes(*options.chr_rom);
            const auto* chr_ptr=reinterpret_cast<const std::uint8_t*>(raw.data());
            if(raw.size()>=16u && raw[0]=='N' && raw[1]=='E' && raw[2]=='S' && raw[3]==0x1a)
                match.sprite_renderer->load_ines_chr_rom(chr_ptr,raw.size());
            else {
                match.sprite_renderer->load_chr_bytes(chr_ptr,raw.size());
                if(match.sprite_renderer->chr_tile_count()>0u) {
                    (void)register_default_ct2_chr_catalog(*match.sprite_renderer,false);
                }
            }
        }
        match.sprite_renderer->set_team_kits(0u,3u,false);
    }
    const auto pack=bytes(options.pack);
    std::optional<std::string> distance,velocity;
    if(options.distance)distance=bytes(*options.distance);
    if(options.velocity)velocity=bytes(*options.velocity);
    match.identity=match_content_identity(pack,distance,velocity);
    if(options.resume) {
        std::ifstream saved(*options.resume,std::ios::binary);
        if(!saved)throw std::runtime_error("Cannot open match save");
        match.state=load_match_save(saved,match.identity);
        (void)match.story.load_story_flow_snapshot_file(classic_sdl_cmsf_sidecar(*options.resume));
    }
    std::istringstream pack_file(pack);
    match.content.data=load_shot_content(pack_file);
    match.content.restart_execution_provider.reset();
    if(options.restart_provider)
        match.content.restart_execution_provider=load_restart_execution_provider(pack,bytes(*options.restart_provider));
    match.password_content.reset();
    if(options.password_content) {
        const auto raw_pwd=bytes(*options.password_content);
        std::istringstream pwd_stream(raw_pwd,std::ios::binary);
        match.password_content=read_classic_original_password_content(pwd_stream);
    }
    if(distance) {std::istringstream file(*distance);match.content.pass_distance=read_pass_distance_content(file);}
    if(velocity) {std::istringstream file(*velocity);match.content.ball_velocity=read_ball_velocity_content(file);}
    if(options.watch) {
        match.playback.emplace(*options.watch,match.content,match.identity);
        if(options.replay_sequence)match.playback->seek(*options.replay_sequence);
    } else if(!options.resume) {
        auto start=create_first_match(options.seed,match.content);
        if(start.unsupported)throw std::runtime_error(std::string("Cannot start match: ")+capability_name(*start.unsupported));
        match.state=std::move(start.state);
    }
    sync_telemetry_on_load(match);
    if(!options.watch && !options.cutin_preview) {
        match.duel_cutin.sync_choreo_from_state(match.state,match.language);
    }
    if(options.story_preview && !options.watch) {
        match.story.preview_entry_scene();
        if(options.render) {
            match.story.set_speed_mode(ClassicDialogueSpeedMode::instant);
            match.story.tick();
        }
    } else if(match.story.is_story_enabled() && !options.watch && !options.render) {
        if(options.story_pack && !options.resume && !options.campaign_intro &&
           match.story.story_flow().current_stage()==0u) {
            (void)match.story.begin_campaign_stage(resolve_classic_sdl_story_stage1(match),true);
        } else {
            match.story.observe_match_state(match.state.session,match.stats,&match.audio_mixer);
        }
    }
    match.extras.push_highlight_frame(match.state, options.render ? 1700000000ULL : 0u);
    if(options.mod_pack && match.mod_manager.has_mod()) {
        match.sp_runtime.set_active_mod_pack(match.mod_manager.manifest().pack_id,*options.mod_pack);
    }
    match.weather_preview_active=options.weather_preview.has_value();
    match.preview_weather_report=options.preview_weather_report;
    match.sp_runtime.on_match_started(match.view_state(),match.language);
    if(options.preview_sp_level_panel)match.sp_runtime.set_level_panel_pinned(true);
    if(options.tutorial_flag)match.sp_runtime.set_tutorial_enabled(true);
    if(options.achievements_flag)match.sp_runtime.toggle_achievements_gallery();
    if(options.save_browser) {
        match.extras.mutable_save_browser().open(match.extras,match.identity,match.language);
    } else if(options.save_browser_preview) {
        match.extras.mutable_save_browser().open_preview(match.extras,match.identity,match.language);
    } else if(options.replay_theater) {
        (void)match.extras.open_replay_theater(match.state,match.language);
        sync_classic_sdl_choreo_replay_theater(match);
    } else if(options.help_card) {
        match.extras.mutable_keybind_help().open();
    } else if(options.stats_drawer) {
        match.extras.mutable_stats_drawer().open();
    } else if(options.mod_browser) {
        match.extras.mutable_mod_browser().open(match.extras,match.mod_manager.mod_root(),match.language);
    } else if(options.mod_browser_preview) {
        match.extras.mutable_mod_browser().open_preview(match.extras,match.mod_manager.mod_root(),match.language);
    } else if(options.settings_card) {
        match.settings_page=0u;match.settings_gfx_cursor=0u;match.extras.mutable_settings_card().open();
        if(options.settings_gfx_card)match.settings_page=1u;
    }
    if(options.duel_preview) {
        match.extras.mutable_duel_overlay().set_preview_enabled(true);
    }
    if(options.cutin_preview) {
        match.duel_cutin.set_preview_beat(*options.cutin_preview,match.state,options.cutin_preview_special);
        match.host_audio.trigger_bgm_duck(45u,2662,8u);
    }
    if(options.story_preview || options.story_cutscene_preview) {
        match.host_audio.trigger_bgm_duck(45u,2662,12u);
    }
    if(options.low_guts_preview) {
        match.extras.set_preview_low_guts(true);
    }
    if(options.pass_target_preview) {
        match.extras.set_preview_pass_target(true);
    }
    if(options.period_banner_preview) {
        match.extras.set_preview_period_banner(true);
    }
    match.preview_kickoff=options.kickoff_preview;
    if(options.weather_preset_preview) {
        match.preview_weather_id=*options.weather_preset_preview;
    }
    if(options.urgent_clock_preview) {
        match.extras.set_preview_urgent_clock(true);
    }
    if(options.goal_flash_preview) {
        match.extras.goal_fx().set_preview(true);
        match.host_audio.trigger_bgm_duck(45u,2662,10u);
    }
    if(options.muted_preview) {
        match.extras.set_preview_muted(true);
    }
    match.perf_hud_visible=options.perf_hud_preview;
    if(options.debug_overlay_preview) {
        match.debug_overlay=true;
    }
    if(options.stats_compare_preview) {
        match.extras.set_preview_stats_compare(true);
        match.extras.mutable_stats_drawer().open();
    }
    if(options.keybinds_preview) {
        match.extras.mutable_keybind_help().open();
    }
    if(options.set_piece_preview) {
        match.extras.set_preview_set_piece(true);
    }
    if(options.special_banner_preview) {
        match.extras.set_preview_special_banner(true);
    }
    if(options.xp_card_preview) {
        match.extras.set_preview_xp_card(true);
    }
    if(options.match_stats_preview) {
        match.extras.set_preview_match_stats(true);
    }
    if(options.subs_preview) {
        match.extras.set_preview_subs(true);
    }
    if(options.tactics_card_preview) {
        match.extras.set_preview_tactics(true);
    }
    if(options.lineup_preview) {
        match.extras.set_preview_lineup(true);
    }
    if(options.action_menu_preview) {
        match.extras.set_preview_action_menu(true);
    }
    if(options.special_picker_preview) {
        match.preview_special_picker=true;
    }
    if(options.restart_preview) {
        match.preview_restart_kind=*options.restart_preview;
    }
    if(options.pause_menu_preview) {
        match.preview_pause_menu=true;
    }
    if(options.pk_shootout_preview) {
        match.extras.set_preview_pk_shootout(true);
    }
    if(options.penalty_scoreboard_preview) {
        match.preview_penalty_scoreboard=true;
        match.extras.set_preview_pk_shootout(true);
    }
    if(options.ct2_cinematic || options.ct2_preview_scene!=ClassicCt2SceneKind::none) {
        match.ct2_cinematic_enabled=true;
        match.ct2_preview_scene=options.ct2_preview_scene;
    } else if(options.ct2_cinematic_explicit_off) {
        match.ct2_cinematic_enabled=false;
        match.ct2_preview_scene=ClassicCt2SceneKind::none;
    }
    if(options.zero_cli && !options.render && !options.self_check_all) {
        const auto env=capture_host_pc_discovery_environment(
            options.argv0_utf8.empty() ? "captain-classic-sdl" : options.argv0_utf8.c_str());
        match.user_config_path=match.extras.has_save_directory()
            ? ((*match.extras.save_directory())/kClassicUserConfigFilename)
            : resolve_classic_config_storage_path(env).config_file;
        match.user_config=load_classic_user_config_with_fallback(match.user_config_path).config;
        if(options.ct2_cinematic || options.ct2_preview_scene!=ClassicCt2SceneKind::none) {
            match.ct2_cinematic_enabled=true;
            match.ct2_preview_scene=options.ct2_preview_scene;
        } else if(options.ct2_cinematic_explicit_off) {
            match.ct2_cinematic_enabled=false;
            match.ct2_preview_scene=ClassicCt2SceneKind::none;
        } else {
            match.ct2_cinematic_enabled=match.user_config.ct2_split_view_default;
        }
        reload_classic_sdl_graphics_from_config(match,&options);
    }
    if(options.story_cutscene_preview) {
        match.extras.set_preview_story_cutscene(true);
    }
    if(options.result_xp_preview) {
        match.preview_result_xp=true;
        const std::uint8_t preview_stg=match.extras.selected_campaign_stage()<34u
            ? match.extras.selected_campaign_stage() : std::uint8_t{0u};
        match.state.session.phase=FieldSessionPhase::match_result_pending;
        match.state.session.score=MatchScoreContext{2u,1u,1u};
        if(!match.state.session.experience)match.state.session.experience=ExperienceState{};
        match.state.session.experience->opponent_stage=preview_stg;
        match.state.session.experience->campaign=default_classic_campaign_for_stage(preview_stg);
        match.state.session.experience->totals[0]=240u;
        if(match.state.session.current.field.roster[0].level<5u) {
            match.state.session.current.field.roster[0].level=5u;
        }
        if(match.state.session.current.field.roster[1].level<6u) {
            match.state.session.current.field.roster[1].level=6u;
        }
        if(!match.state.session.campaign)match.state.session.campaign=ClassicCampaignSessionContext{};
        if(!match.state.session.campaign->last_result) {
            ClassicCompletedMatchRecord rec{};
            rec.finished_stage26=preview_stg;
            rec.goals={2u,1u};
            rec.route=ClassicResultRoute::home_win_scene;
            rec.resumed_stage26=static_cast<std::uint8_t>(std::min<unsigned>(preview_stg+1u,33u));
            rec.awarded_base=std::uint16_t{128u};
            rec.changed_types={std::uint8_t{1u}};
            match.state.session.campaign->last_result=std::move(rec);
        }
        sync_classic_match_flow(match.state,match.flow);
    }
    if(options.focus_pause_preview) {
        match.extras.set_focus_loss_paused(true);
    }
    if(options.campaign_intro) {
        match.extras.mutable_campaign_loop().open_pre_match_intro(
            match.extras.selected_campaign_stage(),match.extras.difficulty().id,options.save_dir);
    }
    match.extras.mutable_campaign_loop().observe_match_state(
        match.state,match.flow,match.content,match.password_content,
        match.extras.difficulty().id,options.save_dir);
    if(options.tactics_preview) {
        match.tactics_overlay=true;
        sync_tactics_ui_from_session(match);
    }
    if(options.password_preview) {
        if(match.password_content && open_classic_password_display(match,std::array<std::uint8_t,2>{0u,0u})) {
            match.password_ui.mode=ClassicPasswordOverlayMode::entry;
            match.password_ui.keyboard=ClassicOriginalPasswordKeyboard{};
            match.password_ui.keyboard.symbols=match.password_ui.encoded_symbols;
            match.password_ui.keyboard.caret=0u;
            match.password_ui.entry_touched=true;
        } else {
            open_classic_password_entry(match);
        }
    }
    if(!options.watch && match.mod_manager.has_scripts()) {
        (void)fire_classic_mod_hook(match,agy::ScriptHook::on_kickoff,classic_period_number(match.state,match.flow));
    }
    init_classic_sdl_foundation(match,options);
}

void init_classic_sdl_foundation(Match& match,const Options& options) {
    auto fcfg=options.foundation;
    fcfg.canvas_width=match.display_width;
    fcfg.canvas_height=height;
    fcfg.pixel_format=ClassicPixelFormat::bgra8888;
    fcfg.original_rules_locked=(match.extras.difficulty().id==agy::DifficultyProfileId::original);
    if(options.render && fcfg.renderer_mode!=ClassicFoundationRendererMode::gl) {
        fcfg.renderer_mode=ClassicFoundationRendererMode::sw;
    }
    if(!fcfg.original_rules_locked && !fcfg.supervisory_port.has_value() && options.mod_pack &&
       classic_mod_pack_showcase_glsl_path(*options.mod_pack).has_value()) {
        fcfg.supervisory_port=std::uint16_t{0u};
    }
    if(!match.foundation.initialize(fcfg))
        throw std::runtime_error("Cannot initialize Classic SDL host foundation runtime");
    (void)match.foundation.cache_match_content(match.content);
    if(match.foundation.stage_cache()!=nullptr && match.extras.selected_campaign_stage()<34u) {
        MatchContent stage_cached=match.content;
        (void)match.foundation.resolve_cached_stage_content(
            match.extras.selected_campaign_stage(),match.content,stage_cached);
    }
    if(options.mod_pack) {
        std::string hr_err;
        (void)attach_classic_mod_pack_with_showcase_glsl(match.foundation,*options.mod_pack,hr_err);
    }
    const bool rebirth_fx=match.extras.difficulty().id!=agy::DifficultyProfileId::original;
    if(!options.weather_preview) {
        sync_classic_lighting_schedule_from_state(match.foundation,match.state,rebirth_fx);
    }
    if(options.weather_preview) {
        if(match.foundation.trigger_weather_effect(*options.weather_preview,1.0f)) {
            match.foundation.ecs().step_presentation(0.06f);
        }
    }
    if(options.boss_moment_preview) {
        const auto* sreg=match.mod_manager.has_scripts() ? &match.mod_manager.script_registry() : nullptr;
        trigger_classic_foundation_boss_moment_preview(
            match.foundation,match.state,sreg,rebirth_fx,true);
    }
    if(options.goal_flash_preview && !options.weather_preview && !options.watch) {
        const auto* sreg=match.mod_manager.has_scripts() ? &match.mod_manager.script_registry() : nullptr;
        std::vector<MatchEvent> preview_events{};
        if(sreg!=nullptr) {
            (void)apply_classic_mod_boss_moment_hook(
                match.foundation,sreg,agy::ScriptHook::on_goal,match.state,preview_events,rebirth_fx,true,true);
        }
        trigger_classic_foundation_goal_showcase_preview(
            match.foundation,match.state,sreg,rebirth_fx,true);
    } else if(!options.boss_moment_preview && !options.weather_preview && !options.watch && match.mod_manager.has_scripts()) {
        const auto* sreg=&match.mod_manager.script_registry();
        std::vector<MatchEvent> preview_events{};
        if(options.cutin_preview) {
            if(*options.cutin_preview==ClassicDuelCutInBeatKind::keeper_duel ||
               *options.cutin_preview==ClassicDuelCutInBeatKind::stunned_keeper) {
                preview_events.push_back(MatchEvent{{ControlPresentationKind::script,10u}});
                (void)apply_classic_mod_boss_moment_hook(
                    match.foundation,sreg,agy::ScriptHook::on_keeper_duel,match.state,preview_events,rebirth_fx,true,true);
            } else {
                preview_events.push_back(MatchEvent{{ControlPresentationKind::script,50u}});
                (void)apply_classic_mod_boss_moment_hook(
                    match.foundation,sreg,agy::ScriptHook::on_shot_compare,match.state,preview_events,rebirth_fx,true,true);
            }
        } else {
            (void)apply_classic_mod_boss_moment_hook(
                match.foundation,sreg,agy::ScriptHook::on_kickoff,match.state,preview_events,rebirth_fx,
                rebirth_fx && match.extras.selected_campaign_stage()>0u,true);
            if(!options.weather_preview) {
                sync_classic_lighting_schedule_from_state(match.foundation,match.state,rebirth_fx);
            }
        }
    }
    if(options.boss_moment_preview || options.goal_flash_preview) {
        soft_clamp_classic_showcase_lighting(match.foundation);
    }
    if(options.mod_shader && options.mod_pack && !match.foundation.original_rules_locked()) {
        const auto mres=apply_classic_mod_custom_shader_by_name(
            match.foundation,*options.mod_pack,*options.mod_shader,match.language);
        if(mres.switched) {
            match.extras.trigger_action_toast(ClassicEventToastKind::shader_switched,mres.toast_label);
        }
    }
    if(options.online_cfg.enabled() && !options.render && !options.watch) {
        auto cfg=options.online_cfg;
        cfg.stage_id=static_cast<std::uint8_t>(std::min<unsigned>(
            std::max<unsigned>(1u,match.extras.selected_campaign_stage()+1u),34u));
        cfg.rebirth_fx=(match.extras.difficulty().id!=agy::DifficultyProfileId::original);
        cfg.rng_seed=options.seed;
        match.online_runtime=std::make_unique<ClassicHostOnlineRuntime>();
        std::string online_err;
        if(!match.online_runtime->start(cfg,online_err)) {
            match.online_runtime.reset();
            throw std::runtime_error(online_err);
        }
    }
}

bool reload_classic_sdl_sprite_pack(Match& match) {
    if(!match.sprite_pack_path)return false;
    if(!match.sprite_renderer)match.sprite_renderer.emplace();
    std::string err;
    const bool ok=match.sprite_renderer->try_reload_manifest_file_atomic(*match.sprite_pack_path,&err);
    const auto tel=match.sprite_renderer->reload_telemetry();
    match.extras.trigger_action_toast(
        ClassicEventToastKind::shader_switched,
        classic_sprite_pack_reload_toast_label(ok,match.language,&tel));
    if(ok)ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
    else ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
    return ok;
}

void sync_classic_sdl_audio(
    Match& match,const MatchRuntimeState& state,const std::optional<PassOutcome>& pass_outcome) {
    const bool allow_boss=match.extras.difficulty().id!=agy::DifficultyProfileId::original;
    const bool boss_active=is_classic_boss_overdrive_active(match.foundation,allow_boss);
    match.host_audio.sync_match_audio(
        state,match.flow,match.story.active(),pass_outcome,boss_active,allow_boss,match.audio_mixer);
}

MatchStepResult apply_live_step(Match& match,const MatchInput& action) {
    const auto sim_start=Clock::now();
    auto result=step_match(match.state,action,match.content);
    const auto sim_us=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-sim_start).count();
    if(sim_us>0 && match.foundation.is_initialized()) {
        match.foundation.record_sim_us(static_cast<std::uint64_t>(sim_us));
    }
    if(!result.unsupported) {
        const bool was_interval=match.flow.stage==ClassicMatchFlowStage::interval;
        const auto prev_stage=match.flow.original.stage;
        const auto previous=match.state;
        observe_classic_match_stats_step(match.state,result.state,match.stats);
        match.state=std::move(result.state);
        const bool rebirth_fx=match.extras.difficulty().id!=agy::DifficultyProfileId::original;
        match.foundation.set_original_rules_locked(!rebirth_fx);
        const auto* sreg=match.mod_manager.has_scripts() ? &match.mod_manager.script_registry() : nullptr;
        match.foundation.consume_match_step(
            match.state,result,sreg,rebirth_fx,1.0f/60.0f,
            rebirth_fx && match.extras.selected_campaign_stage()>0u);
        clamp_classic_foundation_fx_transforms_to_pitch(match.foundation,match.state,rebirth_fx);
        match.duel_cutin.observe_step(
            result.events,previous,match.state,&match.audio_mixer,&match.host_audio,
            &match.foundation,match.extras.render_check_active());
        (void)maybe_trigger_classic_goal_audio_pulse(
            match.foundation,previous,match.state,match.extras.render_check_active());
        apply_classic_mod_boss_moment_step_hooks(
            match.foundation,sreg,previous,match.state,result.events,
            rebirth_fx,rebirth_fx && match.extras.selected_campaign_stage()>0u);
        sync_classic_match_flow(match.state,match.flow);
        step_classic_mod_hooks_and_curves(match,previous);
        if(was_interval && match.flow.stage==ClassicMatchFlowStage::playing &&
           prev_stage>match.seen_story_cutscene &&
           classic_halftime_story_cutscene_id(prev_stage,match.seen_story_cutscene).has_value()) {
            match.seen_story_cutscene=prev_stage;
        }
        if(match.state.session.phase==FieldSessionPhase::restart_tactics)sync_tactics_ui_from_session(match);
        ++match.sprite_anim_tick;
    }
    return result;
}

bool tactics_active(const Match& match) noexcept {
    return !match.playback && (match.state.session.phase==FieldSessionPhase::restart_tactics || match.tactics_overlay);
}

void cycle_classic_tactics_tab(Match& match) {
    const auto next=static_cast<unsigned>(match.tactics_ui.tab)+1u;
    match.tactics_ui.tab=static_cast<ClassicTacticsTab>(next%4u);
    if(match.tactics_ui.tab==ClassicTacticsTab::substitution)
        match.extras.set_tactics_workspace_tab(ClassicTacticsWorkspaceTab::substitution);
    else if(match.tactics_ui.tab==ClassicTacticsTab::match_stats)
        match.extras.set_tactics_workspace_tab(ClassicTacticsWorkspaceTab::match_stats);
    else
        match.extras.set_tactics_workspace_tab(ClassicTacticsWorkspaceTab::formation);
    match.tactics_ui.swap_first_slot.reset();
    match.tactics_ui.selecting_bench=true;
    match.tactics_ui.status_error.clear();
    match.tactics_ui.status_feedback.clear();
    ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
}

void step_classic_sdl_tactics_tab(Match& match,int physical_delta,bool is_cycle) {
    const auto next=match.extras.step_tactics_workspace_tab(physical_delta,match.language,is_cycle);
    match.tactics_ui.tab=(next==ClassicTacticsWorkspaceTab::formation)
        ? ClassicTacticsTab::formation_defense
        : (next==ClassicTacticsWorkspaceTab::substitution ? ClassicTacticsTab::substitution : ClassicTacticsTab::match_stats);
    match.tactics_ui.swap_first_slot.reset();
    match.tactics_ui.selecting_bench=true;
    match.tactics_ui.status_error.clear();
    match.tactics_ui.status_feedback.clear();
    ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
}

void select_classic_tactics_formation_defense(Match& match,std::uint8_t formation,std::uint8_t defense_tactic) {
    match.tactics_ui.formation=formation;
    match.tactics_ui.defense_tactic=defense_tactic;
    match.state.session.current.field=apply_classic_team_tactics(
        match.state.session.current.field,0u,{formation,defense_tactic});
    match.tactics_ui.status_error.clear();
    match.tactics_ui.status_feedback.clear();
    match.extras.notify_tactics_formation_updated(formation,defense_tactic,match.language);
}

bool perform_classic_tactics_outfield_swap(Match& match,std::uint8_t slot_a,std::uint8_t slot_b) {
    const auto swap_res=match.extras.apply_classic_outfield_slot_swap(
        match.state,slot_a,slot_b,match.language,match.audio_mixer,
        match.mod_manager.name_overrides(match.language),&match.host_audio);
    match.tactics_ui.swap_first_slot.reset();
    match.tactics_ui.status_feedback=swap_res.toast_text;
    if(swap_res.applied) {
        match.tactics_ui.status_error.clear();
        return true;
    }
    match.tactics_ui.status_error=swap_res.error_text;
    return false;
}

bool perform_classic_tactics_bench_substitution(Match& match,std::uint8_t active_slot,std::size_t bench_index) {
    const auto sub=match.extras.apply_classic_bench_substitution(
        match.state,match.bench,active_slot,bench_index,
        match.language,match.audio_mixer,match.mod_manager.name_overrides(match.language));
    match.tactics_ui.status_feedback=sub.toast_text;
    if(sub.applied) {
        match.tactics_ui.selecting_bench=true;
        match.tactics_ui.status_error.clear();
        return true;
    }
    match.tactics_ui.status_error=sub.error_text;
    return false;
}

bool confirm_classic_tactics(Match& match,bool return_to_options_menu=false) {
    try {
        const FieldTeamShape shape{match.tactics_ui.formation,match.tactics_ui.defense_tactic};
        if(match.state.session.phase==FieldSessionPhase::restart_tactics) {
            match.state.session=complete_classic_restart_tactics(
                match.state.session,shape,return_to_options_menu);
        } else {
            match.state.session.current.field=apply_classic_team_tactics(
                match.state.session.current.field,0u,shape);
        }
        match.tactics_overlay=false;
        match.tactics_ui.status_error.clear();
        match.tactics_ui.status_feedback.clear();
        match.extras.clear_bench_sub_toast();
        if(!return_to_options_menu) {
            match.extras.notify_tactics_confirmed(match.language);
        }
        return true;
    } catch(const std::exception& err) {
        match.tactics_ui.status_error=err.what();
        return false;
    }
}

void handle_classic_tactics_input(Match& match,std::uint8_t pressed) {
    if(!tactics_active(match))return;
    auto& ui=match.tactics_ui;
    if(pressed & 32u) {cycle_classic_tactics_tab(match);return;}
    if(pressed & 16u) {
        if(confirm_classic_tactics(match,false)) {
            ClassicAudioEventRouter::play_whistle_halftime(match.audio_mixer,&match.host_audio);
        } else {
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
        }
        return;
    }
    const bool sub_confirm=(ui.tab==ClassicTacticsTab::substitution && !ui.selecting_bench);
    const bool swap_confirm=(ui.tab==ClassicTacticsTab::outfield_swap &&
        ui.swap_first_slot && *ui.swap_first_slot!=ui.cursor_slot);
    if(pressed & (1u | 2u | 4u | 8u))ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
    if((pressed & 128u) && !sub_confirm && !swap_confirm)ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
    if(pressed & 64u)ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
    if(ui.tab==ClassicTacticsTab::match_stats) {
        if(pressed & 64u)step_classic_sdl_tactics_tab(match,-1,false);
        return;
    }
    if(ui.tab==ClassicTacticsTab::formation_defense) {
        if(pressed & 8u)ui.formation=static_cast<std::uint8_t>((ui.formation+3u)%4u);
        if(pressed & 4u)ui.formation=static_cast<std::uint8_t>((ui.formation+1u)%4u);
        if(pressed & 2u)ui.defense_tactic=static_cast<std::uint8_t>((ui.defense_tactic+2u)%3u);
        if(pressed & 1u)ui.defense_tactic=static_cast<std::uint8_t>((ui.defense_tactic+1u)%3u);
        if(pressed & (1u | 2u | 4u | 8u | 128u))
            select_classic_tactics_formation_defense(match,ui.formation,ui.defense_tactic);
        if(pressed & 64u)(void)confirm_classic_tactics(match,true);
    } else if(ui.tab==ClassicTacticsTab::outfield_swap) {
        if(pressed & 8u)ui.cursor_slot=ui.cursor_slot<=1u ? std::uint8_t{10} : static_cast<std::uint8_t>(ui.cursor_slot-1u);
        if(pressed & 4u)ui.cursor_slot=ui.cursor_slot>=10u ? std::uint8_t{1} : static_cast<std::uint8_t>(ui.cursor_slot+1u);
        if(pressed & 128u) {
            if(!ui.swap_first_slot)ui.swap_first_slot=ui.cursor_slot;
            else if(*ui.swap_first_slot==ui.cursor_slot)ui.swap_first_slot.reset();
            else (void)perform_classic_tactics_outfield_swap(match,*ui.swap_first_slot,ui.cursor_slot);
        } else if(pressed & 64u) {
            if(ui.swap_first_slot)ui.swap_first_slot.reset();
            else (void)confirm_classic_tactics(match,true);
        }
    } else {
        if(ui.selecting_bench) {
            if(pressed & 8u)ui.bench_cursor=(ui.bench_cursor+kClassicBenchSlotCount-1u)%kClassicBenchSlotCount;
            if(pressed & 4u)ui.bench_cursor=(ui.bench_cursor+1u)%kClassicBenchSlotCount;
            if(pressed & 128u) {
                ui.selecting_bench=false;
                ui.cursor_slot=ui.bench_cursor>=kClassicOutfieldBenchCount ? std::uint8_t{0} :
                    (ui.cursor_slot>=1u && ui.cursor_slot<=10u ? ui.cursor_slot : std::uint8_t{1});
                ui.status_error.clear();
                match.extras.clear_bench_sub_toast();
            } else if(pressed & 64u) {
                (void)confirm_classic_tactics(match,true);
            }
        } else {
            if(ui.bench_cursor>=kClassicOutfieldBenchCount) {
                ui.cursor_slot=0u; // 1A:9A2D locks bench 8..9 strictly to GK slot 0
            } else {
                if(pressed & 8u)ui.cursor_slot=ui.cursor_slot<=1u ? std::uint8_t{10} : static_cast<std::uint8_t>(ui.cursor_slot-1u);
                if(pressed & 4u)ui.cursor_slot=ui.cursor_slot>=10u ? std::uint8_t{1} : static_cast<std::uint8_t>(ui.cursor_slot+1u);
            }
            if(pressed & 128u)(void)perform_classic_tactics_bench_substitution(match,ui.cursor_slot,ui.bench_cursor);
            else if(pressed & 64u) {ui.selecting_bench=true;ui.status_error.clear();}
        }
    }
}

bool open_classic_password_display(Match& match,std::array<std::uint8_t,2> entropy_e1_e2) {
    if(!match.password_content || !match.content.data || !match.content.data->classic_progression)return false;
    match.password_ui.encoded_symbols=encode_classic_campaign_original_password(
        match.campaign_continue,*match.content.data->classic_progression,*match.password_content,entropy_e1_e2);
    match.password_ui.has_encoded_password=true;
    match.password_ui.mode=ClassicPasswordOverlayMode::display;
    match.password_ui.last_apply_accepted.reset();
    match.password_ui.status_text.clear();
    return true;
}

void open_classic_password_entry(Match& match) {
    match.password_ui.mode=ClassicPasswordOverlayMode::entry;
    match.password_ui.keyboard=ClassicOriginalPasswordKeyboard{};
    match.password_ui.entry_touched=false;
    match.password_ui.last_apply_accepted.reset();
    match.password_ui.status_text.clear();
}

bool resume_classic_campaign_from_decoded(Match& match,const ClassicOriginalPasswordDecoded& decoded) {
    if(!match.content.data || !match.content.data->classic_progression ||
       !match.content.data->experience || !match.content.data->classic_fixtures)return false;
    match.campaign_continue=restore_classic_campaign_from_original_password(
        decoded,*match.content.data->classic_progression,
        *match.content.data->experience,*match.content.data->classic_fixtures);
    sync_bench_from_continue_state(match);
    match.password_ui.last_apply_accepted=true;
    match.password_ui.status_text.clear();
    return true;
}

bool submit_classic_password_symbols(Match& match,const std::vector<std::uint8_t>& symbols) {
    if(!match.password_content || !match.content.data || !match.content.data->classic_progression ||
       !match.content.data->experience || !match.content.data->classic_fixtures) {
        match.password_ui.last_apply_accepted=false;
        match.password_ui.status_text.clear();
        match.extras.notify_password_feedback(
            ClassicHostOfflineExtras::PasswordFeedbackKind::incomplete_or_missing_provider,
            std::nullopt,match.language);
        return false;
    }
    try {
        const bool accepted=apply_classic_original_password(
            match.campaign_continue,symbols,*match.password_content,
            *match.content.data->classic_progression,*match.content.data->experience,
            *match.content.data->classic_fixtures);
        match.password_ui.entry_touched=true;
        match.password_ui.last_apply_accepted=accepted;
        if(accepted) {
            sync_bench_from_continue_state(match);
            match.password_ui.status_text.clear();
            match.extras.notify_password_feedback(
                ClassicHostOfflineExtras::PasswordFeedbackKind::applied_ok,
                match.campaign_continue.campaign.current_stage,match.language);
        } else {
            match.password_ui.status_text="Invalid checksum";
            match.extras.notify_password_feedback(
                ClassicHostOfflineExtras::PasswordFeedbackKind::invalid_checksum,
                std::nullopt,match.language);
        }
        return accepted;
    } catch(const std::exception& err) {
        match.password_ui.last_apply_accepted=false;
        match.password_ui.status_text=err.what();
        match.extras.notify_password_feedback(
            ClassicHostOfflineExtras::PasswordFeedbackKind::incomplete_or_missing_provider,
            std::nullopt,match.language);
        return false;
    }
}

bool submit_classic_password_symbols(Match& match,const ClassicOriginalPasswordSymbols& symbols) {
    return submit_classic_password_symbols(
        match,std::vector<std::uint8_t>(symbols.begin(),symbols.end()));
}

void handle_classic_password_input(Match& match,std::uint8_t held,std::uint8_t pressed) {
    if(match.password_ui.mode!=ClassicPasswordOverlayMode::entry || !match.password_content)return;
    const auto polled=poll_classic_original_password_keyboard(
        match.password_ui.keyboard,held,pressed,*match.password_content);
    match.password_ui.keyboard=polled.state;
    if(pressed!=0u)match.password_ui.entry_touched=true;
    if(polled.operation==ClassicOriginalPasswordKeyboardOperation::validate) {
        (void)submit_classic_password_symbols(match,match.password_ui.keyboard.symbols);
    }
}

struct LiveInput {
    ClientButtonSample keys;
    MatchInput action;
};

std::uint16_t sdl_scancode_to_vk(SDL_Scancode sc) noexcept {
    if(sc>=SDL_SCANCODE_A && sc<=SDL_SCANCODE_Z)
        return static_cast<std::uint16_t>('A'+(sc-SDL_SCANCODE_A));
    if(sc>=SDL_SCANCODE_1 && sc<=SDL_SCANCODE_9)
        return static_cast<std::uint16_t>('1'+(sc-SDL_SCANCODE_1));
    if(sc==SDL_SCANCODE_0)return '0';
    if(sc>=SDL_SCANCODE_F1 && sc<=SDL_SCANCODE_F12)
        return static_cast<std::uint16_t>(0x70u+(sc-SDL_SCANCODE_F1));
    switch(sc) {
    case SDL_SCANCODE_SPACE: return 0x20u;
    case SDL_SCANCODE_TAB: return 0x09u;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return 0x0Du;
    case SDL_SCANCODE_BACKSPACE: return 0x08u;
    case SDL_SCANCODE_DELETE: return 0x2Eu;
    case SDL_SCANCODE_ESCAPE: return 0x1Bu;
    case SDL_SCANCODE_LEFT: return 0x25u;
    case SDL_SCANCODE_UP: return 0x26u;
    case SDL_SCANCODE_RIGHT: return 0x27u;
    case SDL_SCANCODE_DOWN: return 0x28u;
    case SDL_SCANCODE_RSHIFT: return 0xA1u;
    case SDL_SCANCODE_LEFTBRACKET: return 0xDBu;
    case SDL_SCANCODE_RIGHTBRACKET: return 0xDDu;
    default: return 0u;
    }
}

void classic_sdl_key_update(Match& match,std::uint16_t vk,bool down) {
    if(vk==0u)return;
    auto& keys=match.keys_down;
    const auto it=std::find(keys.begin(),keys.end(),vk);
    if(down) {
        if(it==keys.end())keys.push_back(vk);
    } else if(it!=keys.end()) {
        keys.erase(it);
    }
    const auto combined=sample_classic_pad(ClassicPadSampler{},match.input_map,match.keys_down).buttons.held;
    constexpr std::uint8_t bits[8]{1u,2u,4u,8u,16u,32u,64u,128u};
    for(const auto bit:bits) {
        const bool now_down=(combined & bit)!=0;
        const bool was_down=(match.kb_combined_held & bit)!=0;
        if(now_down && !was_down)match.kb_buttons.press(bit);
        else if(!now_down && was_down)match.kb_buttons.release(bit);
    }
    match.kb_combined_held=combined;
}

void clear_classic_sdl_keys(Match& match,PracticeSdlInput& input) {
    input.clear();
    match.keys_down.clear();
    if(match.kb_combined_held!=0u) {
        match.kb_buttons.cancel(match.kb_combined_held);
        match.kb_combined_held=0u;
    }
}

std::optional<LiveInput> take_live_input(Match& match,PracticeSdlInput& input) {
    const auto& state=match.state;
    const bool pending=is_placeholder_presentation_pending(state.session);
    const auto& shown=match.presented_placeholder;
    const bool presented=pending && shown && shown->phase==state.session.phase && shown->sequence==state.last_sequence;
    if(pending && !presented) {
        match.presented_placeholder.reset();
        return std::nullopt; // Preserve queued button edges until presentation.
    }
    if(pending && match.ct2_beat.active &&
       match.ct2_beat.phase==state.session.phase &&
       match.ct2_beat.sequence==state.last_sequence &&
       !match.ct2_beat.skip_requested &&
       match.ct2_beat.frames_elapsed<match.ct2_beat.target_frames) {
        return std::nullopt; // Smooth animated CT2 beat in progress before acknowledgement.
    }
    const auto ctrl=input.take(state);
    const auto kb=match.kb_buttons.take(state);
    const ClientButtonSample keys{
        static_cast<std::uint8_t>(ctrl.held | kb.held),
        static_cast<std::uint8_t>(ctrl.pressed | kb.pressed)};
    if(!classic_host_can_step(state.session,keys.pressed))return std::nullopt;
    match.presented_placeholder.reset(); // A presented frame can acknowledge once.
    match.ct2_beat.reset();
    return LiveInput{keys,client_input(state,keys.held,keys.pressed,presented)};
}

std::string ascii_text(std::wstring_view value) {
    std::string out;
    for(const auto c:value)out.push_back(c>=0 && c<=127?static_cast<char>(c):'?');
    return out;
}

std::wstring ltr_embed(std::uint64_t value,bool rtl) {
    auto digits=std::to_wstring(value);
    return rtl ? (L"\u200e"+digits+L"\u200e") : digits;
}

struct Panel {
    std::wstring title;
    std::vector<std::wstring> lines;
    std::string ascii_title;
    std::vector<std::string> ascii_lines;
    bool right_to_left=false;
};

void set_panel_title(Panel& panel,std::wstring_view wide,std::string ascii={}) {
    panel.ascii_title=ascii.empty() ? ascii_text(wide) : std::move(ascii);
    panel.title.assign(wide);
}

void add_panel_line(Panel& panel,std::wstring_view wide,std::string ascii={}) {
    panel.ascii_lines.push_back(ascii.empty() ? ascii_text(wide) : std::move(ascii));
    panel.lines.emplace_back(wide);
}

void add_menu_lines(Panel& panel,const std::array<std::uint8_t,4>& values,int selected,ClassicLanguage lang,int menu_kind_val) {
    const bool rtl=is_classic_rtl(lang);
    for(int idx=0;idx<4;++idx) {
        const std::string amarker=(selected==idx ? "> " : "  ");
        const auto val=values[static_cast<std::size_t>(idx)];
        const std::wstring wname=menu_kind_val>=0
            ? classic_action_label(static_cast<ClassicActionMenuKind>(menu_kind_val),val,lang)
            : (val==255u
                ? std::wstring(classic_ct2_pick(lang,L"Unavailable",L"\u063A\u064A\u0631 \u0645\u062A\u0627\u062D",L"\u9078\u629E\u4E0D\u53EF"))
                : std::wstring(classic_ct2_pick(lang,L"Action ",L"\u0625\u062C\u0631\u0627\u0621 ",L"\u884C\u52D5 "))+ltr_embed(val,rtl));
        std::wstring line_wide(classic_direction_label(static_cast<ClassicDirectionSlot>(idx),lang));
        line_wide+=L"  ";
        line_wide+=wname;
        std::string ascii_line=amarker+directions[static_cast<std::size_t>(idx)]+" "+ascii_text(wname);
        add_panel_line(panel,classic_menu_item_text(line_wide,selected==idx,lang),std::move(ascii_line));
    }
}

void append_stats_lines(Panel& panel,const ClassicMatchStats& stats,ClassicLanguage lang) {
    const bool rtl=is_classic_rtl(lang);
    const auto hp=classic_possession_percent(stats,0u);
    const auto ap=classic_possession_percent(stats,11u);
    const auto& ht=stats.teams[0];
    const auto& at=stats.teams[1];
    add_panel_line(panel,
        classic_ct2_pick(lang,L"Match stats",L"\u0625\u062d\u0635\u0627\u0626\u064a\u0627\u062a \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629",L"\u8a66\u5408\u7d71\u8a08"),
        "Match stats");
    add_panel_line(panel,
        std::wstring(classic_ct2_pick(lang,L"Poss ",L"\u0627\u0644\u0627\u0633\u062a\u062d\u0648\u0627\u0630 ",L"\u652f\u914d\u7387 "))+ltr_embed(hp,rtl)+L"% - "+ltr_embed(ap,rtl)+L"%",
        "Poss "+std::to_string(hp)+"% - "+std::to_string(ap)+"%");
    add_panel_line(panel,
        std::wstring(classic_ct2_pick(lang,L"Shots ",L"\u0627\u0644\u062a\u0633\u062f\u064a\u062f\u0627\u062a ",L"\u30b7\u30e5\u30fc\u30c8 "))+ltr_embed(ht.shots,rtl)+L"("+ltr_embed(ht.shots_on_target,rtl)+L")-"+ltr_embed(at.shots,rtl)+L"("+ltr_embed(at.shots_on_target,rtl)+L")",
        "Shots "+std::to_string(ht.shots)+"("+std::to_string(ht.shots_on_target)+")-"+std::to_string(at.shots)+"("+std::to_string(at.shots_on_target)+")");
    add_panel_line(panel,
        std::wstring(classic_ct2_pick(lang,L"Saves ",L"\u0627\u0644\u062a\u0635\u062f\u064a\u0627\u062a ",L"\u30bb\u30fc\u30d6 "))+ltr_embed(ht.keeper_saves,rtl)+L" - "+ltr_embed(at.keeper_saves,rtl),
        "Saves "+std::to_string(ht.keeper_saves)+" - "+std::to_string(at.keeper_saves));
    add_panel_line(panel,
        std::wstring(classic_ct2_pick(lang,L"Pass ",L"\u0627\u0644\u062a\u0645\u0631\u064a\u0631\u0627\u062a ",L"\u30d1\u30b9 "))+ltr_embed(ht.passes_completed,rtl)+L"/"+ltr_embed(ht.passes_attempted,rtl)+L"-"+ltr_embed(at.passes_completed,rtl)+L"/"+ltr_embed(at.passes_attempted,rtl),
        "Pass "+std::to_string(ht.passes_completed)+"/"+std::to_string(ht.passes_attempted)+"-"+std::to_string(at.passes_completed)+"/"+std::to_string(at.passes_attempted));
    add_panel_line(panel,
        std::wstring(classic_ct2_pick(lang,L"Int ",L"\u0627\u0644\u062a\u062f\u062e\u0644\u0627\u062a ",L"\u30ab\u30c3\u30c8 "))+ltr_embed(ht.interceptions,rtl)+L"-"+ltr_embed(at.interceptions,rtl)+
        std::wstring(classic_ct2_pick(lang,L" Sp ",L" \u062E\u0627\u0635 ",L" \u7279\u6280 "))+ltr_embed(ht.special_moves,rtl)+L"-"+ltr_embed(at.special_moves,rtl),
        "Int "+std::to_string(ht.interceptions)+"-"+std::to_string(at.interceptions)+" Sp "+std::to_string(ht.special_moves)+"-"+std::to_string(at.special_moves));
}

std::string format_symbol_group(const ClassicOriginalPasswordSymbols& symbols,std::size_t begin,std::size_t end) {
    std::string out;
    for(std::size_t idx=begin;idx<end && idx<symbols.size();++idx) {
        if(idx>begin)out.push_back(' ');
        const unsigned v=symbols[idx];
        out.push_back(static_cast<char>('0'+(v/10u)%10u));
        out.push_back(static_cast<char>('0'+(v%10u)));
    }
    return out;
}

Panel password_panel_for(const Match& match) {
    const auto lang=match.language;
    const bool rtl=is_classic_rtl(lang);
    const auto& pw=match.password_ui;
    const auto& cc=match.campaign_continue;
    Panel panel;
    panel.right_to_left=rtl;
    if(pw.mode==ClassicPasswordOverlayMode::display) {
        set_panel_title(panel,
            classic_ct2_pick(lang,L"Original Password",L"\u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631 \u0627\u0644\u0623\u0635\u0644\u064a\u0629",L"\u30d1\u30b9\u30ef\u30fc\u30c9"),
            "Original Password");
        for(std::size_t off=0;off<18u;off+=6u) {
            const auto grp=format_symbol_group(pw.encoded_symbols,off,off+6u);
            add_panel_line(panel,std::wstring(grp.begin(),grp.end()),grp);
        }
        add_panel_line(panel,
            std::wstring(classic_ct2_pick(lang,L"St ",L"\u0645 ",L"\u30b9\u30c6\u30fc\u30b8 "))+ltr_embed(cc.campaign.current_stage,rtl)+
            std::wstring(classic_ct2_pick(lang,L" Act ",L" \u0641 ",L" \u7de8 "))+ltr_embed(cc.campaign_act,rtl),
            "St "+std::to_string(cc.campaign.current_stage)+" Act "+std::to_string(cc.campaign_act));
        add_panel_line(panel,
            std::wstring(classic_ct2_pick(lang,L"M ",L"\u0648 ",L"\u30E2\u30FC\u30C9 "))+ltr_embed(cc.mode446,rtl)+L" L&1 "+ltr_embed(cc.flags448,rtl)+L" S32 "+ltr_embed(cc.misugi44d,rtl),
            "M "+std::to_string(cc.mode446)+" L&1 "+std::to_string(cc.flags448)+" S32 "+std::to_string(cc.misugi44d));
        add_panel_line(panel,classic_ct2_pick(lang,L"P: Close",L"P: \u0625\u063a\u0644\u0627\u0642",L"P: \u9589\u3058\u308b"),"P: Close");
        return panel;
    }

    set_panel_title(panel,
        classic_ct2_pick(lang,L"Password Entry",L"\u0625\u062f\u062e\u0627\u0644 \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631",L"\u30d1\u30b9\u30ef\u30fc\u30c9\u5165\u529b"),
        "Password Entry");
    for(std::size_t off=0;off<18u;off+=6u) {
        const auto grp=format_symbol_group(pw.keyboard.symbols,off,off+6u);
        add_panel_line(panel,std::wstring(grp.begin(),grp.end()),grp);
    }
    add_panel_line(panel,
        std::wstring(classic_ct2_pick(lang,L"Slot ",L"\u062e\u0627\u0646\u0629 ",L"\u6842 "))+ltr_embed(pw.keyboard.caret,rtl)+
        std::wstring(classic_ct2_pick(lang,L" Cell ",L" \u062d\u0631\u0641 ",L" \u6587\u5b57 "))+ltr_embed(pw.keyboard.character_cursor,rtl),
        "Slot "+std::to_string(pw.keyboard.caret)+" Cell "+std::to_string(pw.keyboard.character_cursor));
    if(pw.last_apply_accepted.has_value()) {
        if(*pw.last_apply_accepted) {
            add_panel_line(panel,
                std::wstring(classic_ct2_pick(lang,L"Campaign resumed",L"\u062a\u0645 \u0627\u0633\u062a\u0626\u0646\u0627\u0641 \u0627\u0644\u062d\u0645\u0644\u0629",L"\u30d1\u30b9\u30ef\u30fc\u30c9\u518d\u958b\u5b8c\u4e86"))+L" "+ltr_embed(cc.campaign.current_stage,rtl),
                "Resumed Stage "+std::to_string(cc.campaign.current_stage));
        } else {
            add_panel_line(panel,
                classic_ct2_pick(lang,L"Invalid password",L"\u0643\u0644\u0645\u0629 \u0645\u0631\u0648\u0631 \u063a\u064a\u0631 \u0635\u0627\u0644\u062d\u0629",L"\u30d1\u30b9\u30ef\u30fc\u30c9\u304c\u9055\u3044\u307e\u3059"),
                pw.status_text.empty() ? "Invalid checksum" : pw.status_text.substr(0,22));
        }
    } else {
        add_panel_line(panel,classic_ct2_pick(lang,L"Z:Type Enter:Check",L"Z:\u0625\u062f\u062e\u0627\u0644 Enter:\u0641\u062d\u0635",L"Z:\u5165\u529b Enter:\u78ba\u8a8d"),"Z:Type Enter:Check");
    }
    return panel;
}

Panel tactics_panel_for(const Match& match) {
    const auto lang=match.language;
    const bool rtl=is_classic_rtl(lang);
    const auto& field=match.view_state().session.current.field;
    const auto& ui=match.tactics_ui;
    const auto& bench=match.bench;
    Panel panel;
    panel.right_to_left=rtl;
    set_panel_title(panel,classic_banner_text(ClassicBannerKind::restart_tactics,lang),"Tactics");
    if(ui.tab==ClassicTacticsTab::formation_defense) {
        add_panel_line(panel,
            classic_ct2_pick(lang,L"[1/3] Formation & Def",L"[1/3] \u0627\u0644\u062e\u0637\u0629 \u0648\u0627\u0644\u062f\u0641\u0627\u0639",L"[1/3] \u30d5\u30a9\u30fc\u30e1\u30fc\u30b7\u30e7\u30f3"),
            "[1/3] Form & Def");
        add_panel_line(panel,
            std::wstring(classic_ct2_pick(lang,L"Form ",L"\u062e\u0637\u0629 ",L"\u9663\u5f62 "))+ltr_embed(ui.formation,rtl)+
            std::wstring(classic_ct2_pick(lang,L"  Def ",L"  \u062f\u0641\u0627\u0639 ",L"  \u5b88\u5099 "))+ltr_embed(ui.defense_tactic,rtl),
            "Form "+std::to_string(ui.formation)+"  Def "+std::to_string(ui.defense_tactic));
        add_panel_line(panel,classic_ct2_pick(lang,L"Up/Dn:Form L/R:Def",L"\u0623\u0639\u0644\u0649/\u0623\u0633\u0641\u0644:\u062e\u0637\u0629 \u064a\u0645\u064a\u0646/\u064a\u0633\u0627\u0631:\u062f\u0641\u0627\u0639",L"\u4e0a\u4e0b:\u30d5\u30a9\u30fc\u30e1 \u5de6\u53f3:\u5b88\u5099"),"Up/Dn:Form L/R:Def");
        add_panel_line(panel,classic_ct2_pick(lang,L"Tab:Next Enter:Done",L"Tab:\u0627\u0644\u062a\u0627\u0644\u064a Enter:\u062a\u0645",L"Tab:\u6b21\u3078 Enter:\u5b8c\u4e86"),"Tab:Next Enter:Done");
    } else if(ui.tab==ClassicTacticsTab::outfield_swap) {
        add_panel_line(panel,
            classic_ct2_pick(lang,L"[2/3] Position Swap",L"[2/3] \u062a\u0628\u062f\u064a\u0644 \u0627\u0644\u0645\u0631\u0627\u0643\u0632",L"[2/3] \u30dd\u30b8\u30b7\u30e7\u30f3\u5909\u66f4"),
            "[2/3] Outfield Swap");
        if(ui.swap_first_slot) {
            const auto& first=field.roster[*ui.swap_first_slot];
            add_panel_line(panel,
                std::wstring(classic_ct2_pick(lang,L"A: #",L"\u0623: #",L"1\u4EBA\u76EE: #"))+ltr_embed(*ui.swap_first_slot,rtl)+L" T"+ltr_embed(first.type,rtl),
                "A: #"+std::to_string(*ui.swap_first_slot)+" T"+std::to_string(first.type));
        } else {
            add_panel_line(panel,classic_ct2_pick(lang,L"A: (Pick slot 1..10)",L"A: \u0627\u062e\u062a\u0631 \u0644\u0627\u0639\u0628\u0627\u064b (1..10)",L"A: \u9078\u624b\u9078\u629e (1..10)"),"A: (Pick slot 1..10)");
        }
        const auto& cur=field.roster[ui.cursor_slot];
        add_panel_line(panel,
            classic_menu_item_text(
                classic_roster_entry_text(ui.cursor_slot,classic_player_type_name(cur.type,lang,match.mod_manager.name_overrides(lang)),lang)+
                std::wstring(classic_ct2_pick(lang,L" Lv",L" \u0645.",L" Lv"))+ltr_embed(cur.level,rtl)+L" ("+ltr_embed(cur.stamina,rtl)+L")",
                true,lang),
            "> #"+std::to_string(ui.cursor_slot)+" T"+std::to_string(cur.type)+" Lv"+std::to_string(cur.level));
        add_panel_line(panel,classic_ct2_pick(lang,L"Z:Swap Tab:Next X:Back",L"Z:\u062a\u0628\u062f\u064a\u0644 Tab:\u0627\u0644\u062a\u0627\u0644\u064a X:\u0639\u0648\u062f\u0629",L"Z:\u5165\u66ff Tab:\u6b21\u3078 X:\u623b\u308b"),"Z:Select/Swap Tab:Next X:Back");
    } else if(ui.tab==ClassicTacticsTab::match_stats) {
        add_panel_line(panel,
            classic_ct2_pick(lang,L"[3/3] Match Stats",L"[3/3] \u0625\u062d\u0635\u0627\u0626\u064a\u0627\u062a \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629",L"[3/3] \u8a66\u5408\u7d71\u8a08"),
            "[3/3] Match Stats");
        add_panel_line(panel,classic_ct2_pick(lang,L"Q/E/Tab:Switch Enter:Done",L"Q/E/Tab:\u062a\u0628\u062f\u064a\u0644 Enter:\u062a\u0645",L"Q/E/Tab:\u5207\u66ff Enter:\u5b8c\u4e86"),"Q/E/Tab:Switch Enter:Done");
    } else {
        add_panel_line(panel,
            classic_ct2_pick(lang,L"[3/3] Substitutions",L"[3/3] \u0627\u0644\u062a\u0628\u062f\u064a\u0644\u0627\u062a",L"[3/3] \u9078\u624b\u4ea4\u4ee3"),
            "[3/3] Substitutions");
        add_panel_line(panel,
            std::wstring(classic_ct2_pick(lang,L"Camp ",L"\u062d\u0645\u0644\u0629 ",L"\u7de8 "))+ltr_embed(bench.campaign,rtl)+
            std::wstring(classic_ct2_pick(lang,L" Subs ",L" \u062a\u0628\u062f\u064a\u0644 ",L" \u4ea4\u4ee3 "))+ltr_embed(bench.substitutions_used,rtl)+L"/"+ltr_embed(bench.max_substitutions,rtl),
            "Camp "+std::to_string(bench.campaign)+" Subs "+std::to_string(bench.substitutions_used)+"/"+std::to_string(bench.max_substitutions));
        const auto& b=bench.slots[ui.bench_cursor];
        add_panel_line(panel,
            classic_menu_item_text(
                classic_roster_entry_text(static_cast<std::uint8_t>(ui.bench_cursor+1u),classic_player_type_name(b.type,lang,match.mod_manager.name_overrides(lang)),lang)+
                std::wstring(classic_ct2_pick(lang,L" St",L" \u0644\u064A\u0627\u0642\u0629 ",L" \u30AC\u30C3\u30C4"))+ltr_embed(b.stamina,rtl),
                ui.selecting_bench,lang),
            std::string(ui.selecting_bench ? ">B" : " B")+std::to_string(ui.bench_cursor)+" T"+std::to_string(b.type)+" St"+std::to_string(b.stamina));
        const std::uint8_t active_slot=ui.selecting_bench
            ? (ui.bench_cursor>=kClassicOutfieldBenchCount ? std::uint8_t{0} : ui.cursor_slot)
            : ui.cursor_slot;
        const auto& a=field.roster[active_slot];
        add_panel_line(panel,
            classic_menu_item_text(
                classic_roster_entry_text(active_slot,classic_player_type_name(a.type,lang,match.mod_manager.name_overrides(lang)),lang),
                !ui.selecting_bench,lang),
            std::string(ui.selecting_bench ? " -> #" : ">-> #")+std::to_string(active_slot)+" T"+std::to_string(a.type));
        add_panel_line(panel,classic_ct2_pick(lang,L"Z:Sub X/Bksp:Back Tab:Next",L"Z:\u062a\u0628\u062f\u064a\u0644 X:\u0639\u0648\u062f\u0629 Tab:\u0627\u0644\u062a\u0627\u0644\u064a",L"Z:\u4ea4\u4ee3 X:\u623b\u308b Tab:\u6b21\u3078"),"Z:Sub X:Back Tab:Next");
    }
    {
        const bool show_b=(ui.tab==ClassicTacticsTab::substitution && ui.selecting_bench);
        const std::uint8_t inspect_slot=ui.tab==ClassicTacticsTab::formation_defense
            ? (field.ball_owner<=10u ? field.ball_owner : std::uint8_t{10}) : ui.cursor_slot;
        const auto& sp=field.roster[std::min<std::size_t>(inspect_slot,10u)];
        const auto& sb=bench.slots[std::min(ui.bench_cursor,kClassicBenchSlotCount-1u)];
        const auto s_type=show_b && sb.type ? sb.type : sp.type;
        const auto s_lv=show_b && sb.type ? sb.level : sp.level;
        const auto s_st=show_b && sb.type ? sb.stamina : sp.stamina;
        add_panel_line(panel,
            classic_ct2_pick(lang,L"--- Player Specs ---",L"--- \u0645\u0648\u0627\u0635\u0641\u0627\u062a \u0627\u0644\u0644\u0627\u0639\u0628 ---",L"--- \u9078\u624b\u30b9\u30da\u30c3\u30af ---"),
            "--- Player Specs ---");
        add_panel_line(panel,
            classic_roster_entry_text(show_b ? static_cast<std::uint8_t>(ui.bench_cursor+1u) : inspect_slot,
                                      classic_player_type_name(s_type,lang,match.mod_manager.name_overrides(lang)),lang),
            "Spec");
        add_panel_line(panel,
            std::wstring(classic_ct2_pick(lang,L"Lv ",L"\u0627\u0644\u0645\u0633\u062a\u0648\u0649 ",L"Lv "))+ltr_embed(s_lv,rtl)+L" \u00B7 "+
            std::wstring(classic_ct2_pick(lang,L"Stam ",L"\u0627\u0644\u0644\u064a\u0627\u0642\u0629 ",L"\u30ac\u30c3\u30c4 "))+ltr_embed(s_st,rtl),
            "Lv "+std::to_string(s_lv)+" Stam "+std::to_string(s_st));
    }
    if(!ui.status_feedback.empty()) {
        add_panel_line(panel,ui.status_feedback,ascii_text(ui.status_feedback));
    } else if(!ui.status_error.empty()) {
        const auto short_err=ui.status_error.substr(0,22);
        add_panel_line(panel,std::wstring(short_err.begin(),short_err.end()),short_err);
    }
    return panel;
}

bool panel_suppresses_open_controls(const Match& match) {
    const auto& session=match.view_state().session;
    const auto phase=session.phase;
    const bool pending_special=session.special_move_context && session.special_move_context->menu &&
        session.special_move_context->menu->stage!=SpecialMoveMenuStage::choosing;
    const bool is_interval=match.flow.stage==ClassicMatchFlowStage::interval ||
        is_classic_period_session_phase(phase) ||
        (phase>=FieldSessionPhase::observed_period_display && phase<=FieldSessionPhase::observed_interval_restart);
    const bool is_finished=match.flow.stage==ClassicMatchFlowStage::finished ||
        phase==FieldSessionPhase::match_result_pending;
    return pending_special || is_interval || is_finished || tactics_active(match) ||
           match.password_ui.mode!=ClassicPasswordOverlayMode::hidden ||
           phase==FieldSessionPhase::goal_celebration_pending ||
           classic_lifecycle_text(session,match.language).has_value();
}

Panel panel_for(const Match& match) {
    if(match.password_ui.mode!=ClassicPasswordOverlayMode::hidden)return password_panel_for(match);
    if(tactics_active(match))return tactics_panel_for(match);

    const auto lang=match.language;
    const bool rtl=is_classic_rtl(lang);
    const auto& state=match.view_state();
    const auto& session=state.session;
    const auto& content=*match.content.data;
    const auto phase=session.phase;
    const auto& field=session.current.field;
    const auto chrome=classic_chrome_text(lang);

    Panel panel;
    panel.right_to_left=rtl;

    const bool is_interval=match.flow.stage==ClassicMatchFlowStage::interval ||
        is_classic_period_session_phase(phase) ||
        (phase>=FieldSessionPhase::observed_period_display && phase<=FieldSessionPhase::observed_interval_restart);
    const bool is_finished=match.flow.stage==ClassicMatchFlowStage::finished ||
        phase==FieldSessionPhase::match_result_pending;

    if(const auto lifecycle=classic_lifecycle_text(session,lang)) {
        set_panel_title(panel,lifecycle->title,
            lang==ClassicLanguage::english ? ascii_text(lifecycle->title) :
            (is_finished ? "Match result" : is_interval ? "Halftime" : "Penalty shootout"));
        if(!lifecycle->help.empty()) {
            add_panel_line(panel,lifecycle->help,
                lang==ClassicLanguage::english ? ascii_text(lifecycle->help) :
                ("Score "+std::to_string(match.flow.home_goals)+" : "+std::to_string(match.flow.away_goals)));
        }
        for(std::size_t idx=0;idx<lifecycle->rows.size();++idx) {
            add_panel_line(panel,lifecycle->rows[idx],
                lang==ClassicLanguage::english ? ascii_text(lifecycle->rows[idx]) : ("Item "+std::to_string(idx+1u)));
        }
        if(is_interval && !is_finished) {
            const auto stage=match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0};
            const auto comm_id=classic_halftime_commentary_id(stage);
            add_panel_line(panel,
                std::wstring(classic_ct2_pick(lang,L"Commentary ID ",L"\u0645\u0639\u0631\u0641 \u0627\u0644\u062a\u0639\u0644\u064a\u0642 ",L"\u89e3\u8aacID "))+ltr_embed(comm_id,rtl),
                "Commentary ID "+std::to_string(comm_id));
            if(const auto cutscene=classic_halftime_story_cutscene_id(stage,match.seen_story_cutscene)) {
                add_panel_line(panel,
                    std::wstring(classic_ct2_pick(lang,L"Story scene ID ",L"\u0645\u0634\u0647\u062f \u0627\u0644\u0642\u0635\u0629 ",L"\u30a4\u30d9\u30f3\u30c8ID "))+ltr_embed(*cutscene,rtl),
                    "Cutscene ID "+std::to_string(*cutscene));
            }
            append_stats_lines(panel,match.stats,lang);
        } else if(is_finished) {
            if(match.flow.summary && match.flow.summary->penalties) {
                const auto& pk=*match.flow.summary->penalties;
                add_panel_line(panel,
                    std::wstring(classic_ct2_pick(lang,L"PK ",L"\u062A\u0631\u062C\u064A\u062D ",L"PK\u6226 "))+ltr_embed(pk.home_scored,rtl)+L" - "+ltr_embed(pk.away_scored,rtl),
                    "PK "+std::to_string(pk.home_scored)+" - "+std::to_string(pk.away_scored));
            }
            append_stats_lines(panel,match.stats,lang);
        }
        return panel;
    }

    if(is_interval && !is_finished) {
        set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::halftime,lang)),"Halftime");
        const auto stage=match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0};
        const auto comm_id=classic_halftime_commentary_id(stage);
        add_panel_line(panel,
            std::wstring(classic_ct2_pick(lang,L"Commentary ID ",L"\u0645\u0639\u0631\u0641 \u0627\u0644\u062a\u0639\u0644\u064a\u0642 ",L"\u89e3\u8aacID "))+ltr_embed(comm_id,rtl),
            "Commentary ID "+std::to_string(comm_id));
        if(const auto cutscene=classic_halftime_story_cutscene_id(stage,match.seen_story_cutscene)) {
            add_panel_line(panel,
                std::wstring(classic_ct2_pick(lang,L"Story scene ID ",L"\u0645\u0634\u0647\u062f \u0627\u0644\u0642\u0635\u0629 ",L"\u30a4\u30d9\u30f3\u30c8ID "))+ltr_embed(*cutscene,rtl),
                "Cutscene ID "+std::to_string(*cutscene));
        }
        append_stats_lines(panel,match.stats,lang);
        return panel;
    }

    if(is_finished) {
        set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::full_time,lang)),"Full time");
        add_panel_line(panel,
            classic_score_text(match.flow.home_goals,match.flow.away_goals,lang),
            "Score "+std::to_string(match.flow.home_goals)+" : "+std::to_string(match.flow.away_goals));
        if(match.flow.summary && match.flow.summary->penalties) {
            const auto& pk=*match.flow.summary->penalties;
            add_panel_line(panel,
                std::wstring(classic_ct2_pick(lang,L"PK ",L"\u062A\u0631\u062C\u064A\u062D ",L"PK\u6226 "))+ltr_embed(pk.home_scored,rtl)+L" - "+ltr_embed(pk.away_scored,rtl),
                "PK "+std::to_string(pk.home_scored)+" - "+std::to_string(pk.away_scored));
        }
        append_stats_lines(panel,match.stats,lang);
        return panel;
    }

    if(session.special_move_context && session.special_move_context->menu) {
        const auto& selected=*session.special_move_context->menu;
        const bool denied=selected.stage==SpecialMoveMenuStage::denied;
        set_panel_title(panel,
            std::wstring(classic_banner_text(denied ? ClassicBannerKind::insufficient_stamina : ClassicBannerKind::choose_move,lang)),
            denied ? "Not enough stamina" : "Choose a move");
        if(selected.stage==SpecialMoveMenuStage::choosing) {
            const unsigned first=selected.chooser.cursor>4?selected.chooser.cursor-4u:0u;
            const auto end=std::min<unsigned>(static_cast<unsigned>(selected.chooser.special_options.size()+1u),first+6u);
            for(unsigned idx=first;idx<end;++idx) {
                const bool sel=idx==selected.chooser.cursor;
                const auto prefix=std::string(sel?"> ":"  ");
                add_panel_line(panel,
                    classic_menu_item_text(classic_special_move_label(idx,lang),sel,lang),
                    prefix+(idx ? "Special move "+std::to_string(idx) : "Normal move"));
            }
        }
    } else if(phase==FieldSessionPhase::human_action_menu && session.action) {
        set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::choose_action,lang)),"Choose an action");
        if(const auto view=match_action_menu_view(session,content)) {
            if(view->kind==ClassicActionMenuKind::area_keeper_defense) {
                set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::choose_keeper_action,lang)),"Goalkeeper action");
            }
            add_menu_lines(panel,view->directions,(session.action->cursor & 128u) ? static_cast<int>(session.action->cursor & 3u) : -1,lang,static_cast<int>(view->kind));
        }
    } else if(session.phase==FieldSessionPhase::ordinary_human_pass_target ||
              (session.phase==FieldSessionPhase::ordinary_pass_defender_compared && session.area_sequence_result==4)) {
        const bool chooser=state.target_chooser.has_value();
        set_panel_title(panel,
            std::wstring(classic_banner_text(chooser ? ClassicBannerKind::choose_teammate : ClassicBannerKind::choose_pass_target,lang)),
            chooser ? "Choose a teammate" : "Choose a pass target");
        if(chooser && session.ordinary_pass_candidates) {
            const auto& candidates=session.ordinary_pass_candidates->candidates;
            for(unsigned idx=0;idx<candidates.allied_count && idx<candidates.ids.size();++idx) {
                const bool sel=idx==state.target_chooser->index;
                const auto pid=candidates.ids[idx];
                const auto ptype=field.roster[std::min<std::size_t>(pid,21u)].type;
                const auto entry=classic_roster_entry_text(pid,classic_player_type_name(ptype,lang,match.mod_manager.name_overrides(lang)),lang);
                add_panel_line(panel,
                    classic_menu_item_text(entry,sel,lang),
                    std::string(sel?"> Player ":"  Player ")+std::to_string(pid));
            }
        } else {
            add_panel_line(panel,std::wstring(chrome.pass_target_help),"Aim the gold cursor.");
        }
    } else if(phase==FieldSessionPhase::keeper_presentation_pending && field.side==11 && session.action &&
              session.action->menu_route==4 && content.action_menu && content.action_menu->keeper_directions) {
        set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::choose_keeper_action,lang)),"Goalkeeper action");
        add_menu_lines(panel,*content.action_menu->keeper_directions,(session.action->cursor & 128u) ? static_cast<int>(session.action->cursor & 3u) : -1,lang,static_cast<int>(ClassicActionMenuKind::keeper_save));
    } else if((phase==FieldSessionPhase::keeper_area_defense_ready || phase==FieldSessionPhase::keeper_area_defense_poll) &&
              session.action && session.area_defense && session.scheduling && content.area_defense_menu) {
        set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::choose_defense,lang)),"Choose a defense");
        const auto cursor=session.action->cursor;
        if(cursor>=field.selected_defenders) {
            add_panel_line(panel,std::wstring(chrome.defenders_set_prompt),"Defenders set. Press Z.");
        } else {
            const auto id=session.scheduling->selected_ids[cursor];
            const auto& content_menu=*content.area_defense_menu;
            const auto* choices=id ? &content_menu.directions[session.action->menu_route==1 ? 1 : 2] :
                (content_menu.home_keeper_directions ? &*content_menu.home_keeper_directions : nullptr);
            add_panel_line(panel,classic_player_slot_text(id,lang),id ? "Defender "+std::to_string(id) : "Goalkeeper");
            if(choices) {
                const auto action=session.area_defense->actions[cursor];
                const auto found=std::find(choices->begin(),choices->end(),action);
                add_menu_lines(panel,*choices,action==255 ? -1 : static_cast<int>(found-choices->begin()),lang,-1);
            }
        }
    } else if(phase==FieldSessionPhase::field_contact_pending && state.defense_menu &&
              state.defense_menu->stage==MatchDefenseStage::polling && content.area_defense_menu) {
        set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::choose_defense,lang)),"Choose a defense");
        const auto& defense=*state.defense_menu;
        if(defense.poll.cursor>=defense.defender_count) {
            add_panel_line(panel,std::wstring(chrome.defenders_set_prompt),"Defenders set. Press Z.");
        } else {
            add_panel_line(panel,
                classic_defender_order_text(defense.poll.cursor+1u,defense.defender_count,lang),
                "Defender "+std::to_string(defense.poll.cursor+1)+" of "+std::to_string(defense.defender_count));
            const auto& choices=content.area_defense_menu->directions[0];
            const auto action=defense.poll.defense.actions[defense.poll.cursor];
            const auto found=std::find(choices.begin(),choices.end(),action);
            add_menu_lines(panel,choices,action==255 ? -1 : static_cast<int>(found-choices.begin()),lang,static_cast<int>(ClassicActionMenuKind::field_defense));
        }
    } else if(const auto player=open_play_player(state)) {
        const bool mine=field.side==0;
        set_panel_title(panel,
            std::wstring(classic_banner_text(mine ? ClassicBannerKind::your_possession : ClassicBannerKind::opponent_possession,lang)),
            mine ? "Your possession" : "Opponent possession");
        add_panel_line(panel,
            classic_controlled_player_text(*player,mine,lang),
            "You control player "+std::to_string(*player));
    } else if(phase>=FieldSessionPhase::goal_kickoff_pending && phase<=FieldSessionPhase::kickoff_control_pending) {
        set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::kickoff,lang)),"Kickoff");
    } else if(phase==FieldSessionPhase::goal_celebration_pending) {
        set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::goal,lang)),"Goal");
    } else {
        set_panel_title(panel,std::wstring(classic_banner_text(ClassicBannerKind::play_in_progress,lang)),"Play in progress");
    }
    return panel;
}

void outline(SDL_Renderer* renderer,SDL_Rect rect,SDL_Color color) {
    SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,255);
    SDL_RenderDrawRect(renderer,&rect);
}

inline SDL_Color sdl_rgb(ClassicRgbaColor c) noexcept {
    return SDL_Color{c.r,c.g,c.b,255};
}

void draw_sdl_kit_chip(SDL_Renderer* r,int x,int y,int pw,int sw,int h,const ClassicTeamKit& k,SDL_Color bd) {
    SDL_SetRenderDrawColor(r,k.jersey_primary.r,k.jersey_primary.g,k.jersey_primary.b,255);
    const SDL_Rect r1{x,y,pw,h};
    SDL_RenderFillRect(r,&r1);
    SDL_SetRenderDrawColor(r,k.jersey_secondary.r,k.jersey_secondary.g,k.jersey_secondary.b,255);
    const SDL_Rect r2{x+pw,y,sw,h};
    SDL_RenderFillRect(r,&r2);
    outline(r,{x,y,pw+sw,h},bd);
}

inline int sdl_pitch_x(const SDL_Rect& pitch,int x) noexcept { return pitch.x+(x-48)*pitch.w/160; }
inline int sdl_pitch_y(const SDL_Rect& pitch,int y) noexcept { return pitch.y+(y-80)*pitch.h/96; }

void disc(SDL_Renderer* renderer,int x,int y,int radius,SDL_Color color) {
    SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,255);
    for(int dy=-radius;dy<=radius;++dy) {
        const int extent=static_cast<int>(std::sqrt(radius*radius-dy*dy));
        SDL_RenderDrawLine(renderer,x-extent,y+dy,x+extent,y+dy);
    }
}

void wrapped(SDL_Renderer* renderer,std::string_view value,int x,int y,int pixels,int scale,SDL_Color color) {
    const auto columns=static_cast<std::size_t>(std::max(1,pixels/(6*scale)));
    while(!value.empty()) {
        auto length=std::min(value.size(),columns);
        if(length<value.size()) {
            const auto space=value.rfind(' ',length);
            if(space!=std::string_view::npos && space>0)length=space;
        }
        text(renderer,value.substr(0,length),x,y,scale,color);
        value.remove_prefix(length);
        while(!value.empty() && value.front()==' ')value.remove_prefix(1);
        y+=11*scale;
    }
}

std::wstring classic_hud_clock_wide(const PhaseSessionState& session,ClassicLanguage language) {
    const std::uint8_t p=(session.lifecycle && session.lifecycle->period27)
        ? *session.lifecycle->period27 : std::uint8_t{0};
    const auto period=(p<=3u) ? static_cast<ClassicMatchPeriod>(p) : ClassicMatchPeriod::first_half;
    const std::uint16_t min_half=(p>=2u) ? std::uint16_t{90} : std::uint16_t{180};
    const std::uint16_t half_clock=std::max<std::uint16_t>(min_half,session.current.clock.remaining);
    const auto minute=classic_match_minute(period,half_clock,session.current.clock.remaining);
    const auto formatted=format_classic_match_minute(minute);
    const std::wstring wmin(formatted.begin(),formatted.end());
    switch(language) {
    case ClassicLanguage::english:return L"Clock "+ltr_embed(session.current.clock.remaining,false)+L" ("+wmin+L")";
    case ClassicLanguage::arabic:return L"\u0627\u0644\u0648\u0642\u062a "+ltr_embed(session.current.clock.remaining,true)+L" \u00b7 \u200e"+wmin+L"\u200e";
    case ClassicLanguage::japanese:return L"\u6642\u9593 "+ltr_embed(session.current.clock.remaining,false)+L" ("+wmin+L")";
    }
    return L"";
}

struct ClassicSdlRenderCache {
    struct TextEntry {
        SDL_Texture* texture=nullptr;
        int w=0;
        int h=0;
    };
    SDL_Texture* sprite_texture=nullptr;
    int sprite_w=0;
    int sprite_h=0;
    SDL_Texture* fx_texture=nullptr;
    int fx_w=0;
    int fx_h=0;
    SDL_Texture* portrait_textures[6]{nullptr,nullptr,nullptr,nullptr,nullptr,nullptr};
    int portrait_w[6]{0,0,0,0,0,0};
    int portrait_h[6]{0,0,0,0,0,0};
#ifdef _WIN32
    std::unordered_map<std::uint64_t,HFONT> fonts{};
    std::unordered_map<std::wstring,TextEntry> texts{};
    ClassicLanguage active_language=ClassicLanguage::english;
#endif

    ClassicSdlRenderCache()=default;
    ClassicSdlRenderCache(const ClassicSdlRenderCache&)=delete;
    ClassicSdlRenderCache& operator=(const ClassicSdlRenderCache&)=delete;

    ~ClassicSdlRenderCache() { reset(); }

    void reset() {
        if(sprite_texture) {
            SDL_DestroyTexture(sprite_texture);
            sprite_texture=nullptr;
        }
        sprite_w=0;
        sprite_h=0;
        if(fx_texture) {
            SDL_DestroyTexture(fx_texture);
            fx_texture=nullptr;
        }
        fx_w=0;
        fx_h=0;
        for(std::size_t idx=0;idx<6u;++idx) {
            if(portrait_textures[idx]) {
                SDL_DestroyTexture(portrait_textures[idx]);
                portrait_textures[idx]=nullptr;
            }
            portrait_w[idx]=0;
            portrait_h[idx]=0;
        }
#ifdef _WIN32
        for(const auto& kv:texts) {
            if(kv.second.texture)SDL_DestroyTexture(kv.second.texture);
        }
        texts.clear();
        for(const auto& kv:fonts) {
            if(kv.second)DeleteObject(kv.second);
        }
        fonts.clear();
#endif
    }

#ifdef _WIN32
    static bool has_japanese_codepoint(std::wstring_view text) noexcept {
        for(const wchar_t ch : text) {
            const unsigned code=static_cast<unsigned>(ch);
            if((code>=0x3040u && code<=0x30FFu) ||
               (code>=0x4E00u && code<=0x9FFFu) ||
               (code>=0xFF00u && code<=0xFFEFu) ||
               (code>=0x3000u && code<=0x303Fu)) {
                return true;
            }
        }
        return false;
    }

    static const wchar_t* resolve_japanese_gdi_face() {
        static const wchar_t* cached=[]() -> const wchar_t* {
            auto has_face=[](const wchar_t* face) -> bool {
                struct Probe { const wchar_t* target; bool found; } probe{face,false};
                LOGFONTW lf{};
                lf.lfCharSet=SHIFTJIS_CHARSET;
                for(std::size_t idx=0u;idx+1u<LF_FACESIZE && face[idx]!=L'\0';++idx) {
                    lf.lfFaceName[idx]=face[idx];
                }
                const HDC dc=CreateCompatibleDC(nullptr);
                if(!dc)return false;
                EnumFontFamiliesExW(dc,&lf,[](const LOGFONTW*,const TEXTMETRICW*,DWORD,LPARAM lp) -> int {
                    auto* p=reinterpret_cast<Probe*>(lp);
                    p->found=true;
                    return 0;
                },reinterpret_cast<LPARAM>(&probe),0);
                DeleteDC(dc);
                return probe.found;
            };
            if(has_face(L"Yu Gothic UI"))return L"Yu Gothic UI";
            if(has_face(L"Meiryo"))return L"Meiryo";
            return L"Segoe UI";
        }();
        return cached;
    }

    HFONT get_font(int font_size,bool bold,DWORD charset) {
        const bool ja_face=(charset==SHIFTJIS_CHARSET);
        const std::uint64_t key=(static_cast<std::uint64_t>(static_cast<std::uint32_t>(font_size))<<33u)|
                                (static_cast<std::uint64_t>(charset & 0xFFu)<<2u)|
                                (ja_face ? 2ULL : 0ULL)|
                                (bold ? 1ULL : 0ULL);
        const auto it=fonts.find(key);
        if(it!=fonts.end())return it->second;
        if(fonts.size()>=64u) {
            for(const auto& kv:fonts) {
                if(kv.second)DeleteObject(kv.second);
            }
            fonts.clear();
        }
        const wchar_t* face=ja_face ? resolve_japanese_gdi_face() : L"Segoe UI";
        const HFONT font=CreateFontW(-font_size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,charset,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,face);
        if(font)fonts.emplace(key,font);
        return font;
    }
#endif

    SDL_Texture* ensure_sprite_texture(SDL_Renderer* renderer,int w,int h) {
        if(sprite_texture && sprite_w==w && sprite_h==h)return sprite_texture;
        if(sprite_texture) {
            SDL_DestroyTexture(sprite_texture);
            sprite_texture=nullptr;
        }
        sprite_texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,w,h);
        if(sprite_texture) {
            sprite_w=w;
            sprite_h=h;
        } else {
            sprite_w=0;
            sprite_h=0;
        }
        return sprite_texture;
    }

    SDL_Texture* ensure_fx_texture(SDL_Renderer* renderer,int w,int h) {
        if(fx_texture && fx_w==w && fx_h==h)return fx_texture;
        if(fx_texture) {
            SDL_DestroyTexture(fx_texture);
            fx_texture=nullptr;
        }
        fx_texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,w,h);
        if(fx_texture) {
            fx_w=w;
            fx_h=h;
        } else {
            fx_w=0;
            fx_h=0;
        }
        return fx_texture;
    }

    void draw_portrait_surface(SDL_Renderer* renderer,std::size_t slot_idx,const ClassicRgbaSurface& surf,
                              int x,int y,int size) {
        if(slot_idx>=6u || surf.empty())return;
        auto*& tex=portrait_textures[slot_idx];
        if(!tex || portrait_w[slot_idx]!=surf.width || portrait_h[slot_idx]!=surf.height) {
            if(tex) {
                SDL_DestroyTexture(tex);
                tex=nullptr;
            }
            tex=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,surf.width,surf.height);
            if(!tex) {
                portrait_w[slot_idx]=0;
                portrait_h[slot_idx]=0;
                return;
            }
            SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_BLEND);
            portrait_w[slot_idx]=surf.width;
            portrait_h[slot_idx]=surf.height;
        }
        SDL_UpdateTexture(tex,nullptr,surf.data(),surf.stride);
        const SDL_Rect dst{x,y,size,size};
        SDL_RenderCopy(renderer,tex,nullptr,&dst);
    }

    void draw_label(SDL_Renderer* renderer,std::wstring_view wtext,std::string_view ascii_fallback,
                    int x,int y,int max_w,int max_h,int font_size,SDL_Color color,bool bold,
                    bool rtl,bool centered,bool wrap) {
        if(wtext.empty() && ascii_fallback.empty())return;
        if(max_w<=0 || max_h<=0)return;
#ifdef _WIN32
        const bool use_ja=(!rtl && (active_language==ClassicLanguage::japanese || has_japanese_codepoint(wtext)));
        const DWORD charset=rtl ? ARABIC_CHARSET : (use_ja ? SHIFTJIS_CHARSET : DEFAULT_CHARSET);
        const std::wstring key=std::to_wstring(font_size)+L"|"+std::to_wstring(bold ? 1 : 0)+L"|"+
                               std::to_wstring(rtl ? 1 : 0)+L"|"+std::to_wstring(centered ? 1 : 0)+L"|"+
                               std::to_wstring(wrap ? 1 : 0)+L"|"+std::to_wstring(max_w)+L"|"+
                               std::to_wstring(max_h)+L"|"+std::to_wstring(charset)+L"|"+
                               std::to_wstring((static_cast<std::uint32_t>(color.r)<<16u)|
                                              (static_cast<std::uint32_t>(color.g)<<8u)|color.b)+L"|"+
                               std::wstring(wtext);
        auto it=texts.find(key);
        if(it==texts.end()) {
            if(texts.size()>=512u) {
                for(const auto& kv:texts) {
                    if(kv.second.texture)SDL_DestroyTexture(kv.second.texture);
                }
                texts.clear();
            }
            const UINT align=(rtl ? DT_RTLREADING : 0) | (centered ? DT_CENTER : (rtl ? DT_RIGHT : DT_LEFT));
            const UINT base_flags=align | DT_NOPREFIX | (wrap ? DT_WORDBREAK : DT_SINGLELINE);
            const HDC dc=CreateCompatibleDC(nullptr);
            if(!dc)return;
            int chosen_size=std::max(8,font_size);
            RECT measured{0,0,max_w,max_h};
            HFONT font=nullptr;
            HGDIOBJ old_font=nullptr;
            bool overflowed_single=false;
            for(;chosen_size>=8;--chosen_size) {
                font=get_font(chosen_size,bold,charset);
                old_font=font ? SelectObject(dc,font) : nullptr;
                measured={0,0,max_w,0};
                DrawTextW(dc,wtext.data(),static_cast<int>(wtext.size()),&measured,base_flags | DT_CALCRECT);
                const int mh=measured.bottom-measured.top;
                const int mw=measured.right-measured.left;
                if((mh<=max_h && (wrap || mw<=max_w)) || chosen_size==8) {
                    overflowed_single=(!wrap && (mw>max_w || mh>max_h));
                    break;
                }
                if(old_font)SelectObject(dc,old_font);
            }
            const UINT flags=base_flags | (overflowed_single ? DT_END_ELLIPSIS : 0u);
            const int tw=std::max(1,std::min(max_w,static_cast<int>(measured.right-measured.left+4)));
            const int th=std::max(1,std::min(max_h,static_cast<int>(measured.bottom-measured.top+2)));
            BITMAPINFO info{};
            info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=tw;
            info.bmiHeader.biHeight=-th;
            info.bmiHeader.biPlanes=1;
            info.bmiHeader.biBitCount=32;
            info.bmiHeader.biCompression=BI_RGB;
            void* bits=nullptr;
            const HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
            TextEntry entry{};
            if(bmp && bits) {
                const auto old_bmp=SelectObject(dc,bmp);
                std::fill_n(static_cast<std::uint32_t*>(bits),static_cast<std::size_t>(tw*th),0u);
                SetBkMode(dc,TRANSPARENT);
                SetTextColor(dc,RGB(255,255,255));
                RECT draw_rect{0,0,tw,th};
                DrawTextW(dc,wtext.data(),static_cast<int>(wtext.size()),&draw_rect,flags);
                GdiFlush();
                const auto* src=static_cast<const std::uint8_t*>(bits);
                std::vector<std::uint32_t> argb(static_cast<std::size_t>(tw*th),0u);
                const std::uint32_t rgb_mask=(static_cast<std::uint32_t>(color.r)<<16u)|
                                             (static_cast<std::uint32_t>(color.g)<<8u)|
                                             static_cast<std::uint32_t>(color.b);
                for(int idx=0;idx<tw*th;++idx) {
                    const std::uint8_t cov=std::max({src[idx*4+0],src[idx*4+1],src[idx*4+2]});
                    argb[static_cast<std::size_t>(idx)]=(static_cast<std::uint32_t>(cov)<<24u)|rgb_mask;
                }
                SDL_Texture* tex=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STATIC,tw,th);
                if(tex) {
                    SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_BLEND);
                    SDL_UpdateTexture(tex,nullptr,argb.data(),tw*4);
                    entry={tex,tw,th};
                }
                SelectObject(dc,old_bmp);
            }
            if(bmp)DeleteObject(bmp);
            if(old_font)SelectObject(dc,old_font);
            DeleteDC(dc);
            it=texts.emplace(key,entry).first;
        }
        if(it->second.texture) {
            int dx=x;
            if(centered)dx=x+(max_w-it->second.w)/2;
            else if(rtl)dx=x+(max_w-it->second.w);
            const SDL_Rect dst{dx,y,it->second.w,it->second.h};
            SDL_RenderCopy(renderer,it->second.texture,nullptr,&dst);
        }
#else
        const int scale=std::max(1,font_size>=24 ? 3 : font_size>=16 ? 2 : 1);
        if(wrap)wrapped(renderer,ascii_fallback,x,y,max_w,scale,color);
        else text(renderer,ascii_fallback,x,y,scale,color);
#endif
    }

    void draw_label(SDL_Renderer* renderer,std::wstring_view wtext,
                    int x,int y,int max_w,int max_h,int font_size,SDL_Color color,bool bold,
                    bool rtl,bool centered,bool wrap) {
#ifdef _WIN32
        draw_label(renderer,wtext,std::string_view{},x,y,max_w,max_h,font_size,color,bold,rtl,centered,wrap);
#else
        const std::string fallback=ascii_text(wtext);
        draw_label(renderer,wtext,fallback,x,y,max_w,max_h,font_size,color,bold,rtl,centered,wrap);
#endif
    }
};

enum class ClassicSdlDrawLayer : std::uint8_t {
    all = 0,
    world_only = 1,
    ui_and_modals_only = 2
};

void draw_sdl_contextual_legend_strip(
    SDL_Renderer* renderer,
    ClassicSdlRenderCache& cache,
    ClassicLanguage lang,
    int strip_x,
    int strip_y,
    int strip_w,
    int strip_h,
    ClassicContextualLegendContext ctx,
    bool alt_flag,
    SDL_Color primary_bg,
    SDL_Color primary_bar,
    bool outline_primary_gold) {
    const bool rtl=is_classic_rtl(lang);
    const auto leg=build_classic_contextual_legend_strip(ctx,lang,alt_flag);
    const std::size_t n=leg.active_pill_count;
    if(n==0u)return;
    const int lgap=(n>=5u) ? 5 : 6;
    const int pw=(strip_w-lgap*static_cast<int>(n-1u))/static_cast<int>(n);
    for(std::size_t col=0u;col<n;++col) {
        const auto& pill=leg.pills[col];
        const int px=strip_x+static_cast<int>(col)*(pw+lgap);
        const SDL_Color pbg=pill.primary ? primary_bg : SDL_Color{18,40,56,255};
        const SDL_Color pbd=pill.primary
            ? (outline_primary_gold ? gold : SDL_Color{96,214,152,255})
            : SDL_Color{76,122,148,255};
        fill(renderer,px,strip_y,pw,strip_h,pbg);
        outline(renderer,{px,strip_y,pw,strip_h},pbd);
        if(pill.primary) {
            fill(renderer,rtl ? (px+pw-3) : px,strip_y,3,strip_h,primary_bar);
        }
        cache.draw_label(renderer,pill.formatted_text,
                         px+4,strip_y+2,pw-8,strip_h-4,9,
                         pill.primary ? gold : paper,pill.primary,rtl,true,false);
    }
}

void draw_sdl_xp_card_box(SDL_Renderer* renderer,ClassicSdlRenderCache& cache,bool rtl,
                          const ClassicXpProgressionView& xp_v,int bx,int by,int bw,int bh) {
    const SDL_Color bd_col=(xp_v.cup_milestone_ribbon || xp_v.leveled_up) ? gold : SDL_Color{96,214,152,255};
    fill(renderer,bx,by,bw,bh,ink);
    outline(renderer,{bx,by,bw,bh},bd_col);
    outline(renderer,{bx+2,by+2,bw-4,bh-4},
            xp_v.cup_milestone_ribbon ? SDL_Color{255,224,112,255} : SDL_Color{60,198,138,255});

    if(xp_v.cup_milestone_ribbon && !xp_v.cup_ribbon_badge.empty()) {
        constexpr int badge_w=172,rib_w=144,gap_r=6;
        const int hdr_w=std::max(100,bw-24-badge_w-rib_w-gap_r*2);
        const int hdr_x=rtl ? (bx+12+badge_w+gap_r+rib_w+gap_r) : (bx+12);
        const int rib_x=rtl ? (bx+12+badge_w+gap_r) : (bx+bw-12-badge_w-gap_r-rib_w);
        const int bdg_x=rtl ? (bx+12) : (bx+bw-12-badge_w);
        cache.draw_label(renderer,xp_v.header_label,"Post-Match XP",hdr_x,by+7,hdr_w,20,12,gold,true,rtl,true,false);
        fill(renderer,rib_x,by+6,rib_w,20,SDL_Color{68,52,16,255});
        outline(renderer,{rib_x,by+6,rib_w,20},gold);
        cache.draw_label(renderer,xp_v.cup_ribbon_badge,"Cup Ribbon",rib_x+4,by+7,rib_w-8,18,10,
                         SDL_Color{255,232,138,255},true,rtl,true,false);
        fill(renderer,bdg_x,by+6,badge_w,20,xp_v.leveled_up ? SDL_Color{22,82,56,255} : SDL_Color{24,52,70,255});
        outline(renderer,{bdg_x,by+6,badge_w,20},bd_col);
        cache.draw_label(renderer,xp_v.level_badge,"Level Badge",bdg_x+4,by+7,badge_w-8,18,10,
                         xp_v.leveled_up ? SDL_Color{196,255,214,255} : gold,true,rtl,true,false);
    } else {
        constexpr int badge_w=206;
        const int hdr_x=rtl ? (bx+12+badge_w+8) : (bx+12);
        const int hdr_w=std::max(140,bw-24-badge_w-8);
        const int bdg_x=rtl ? (bx+12) : (bx+bw-12-badge_w);
        cache.draw_label(renderer,xp_v.header_label,"Post-Match XP",hdr_x,by+7,hdr_w,20,13,gold,true,rtl,true,false);
        fill(renderer,bdg_x,by+6,badge_w,20,xp_v.leveled_up ? SDL_Color{22,82,56,255} : SDL_Color{24,52,70,255});
        outline(renderer,{bdg_x,by+6,badge_w,20},bd_col);
        cache.draw_label(renderer,xp_v.level_badge,"Level Badge",bdg_x+4,by+7,badge_w-8,18,11,
                         xp_v.leveled_up ? SDL_Color{196,255,214,255} : gold,true,rtl,true,false);
    }
    fill(renderer,bx+10,by+30,bw-20,2,SDL_Color{48,88,108,255});

    const int half_w=(bw-32)/2;
    const int col1_x=rtl ? (bx+bw-12-half_w) : (bx+12);
    const int col2_x=rtl ? (bx+12) : (bx+bw-12-half_w);
    cache.draw_label(renderer,xp_v.player_label,"Player",col1_x,by+36,half_w,18,12,
                     SDL_Color{187,224,240,255},true,rtl,false,false);
    cache.draw_label(renderer,xp_v.xp_gained_line,"Match XP",col2_x,by+36,half_w,18,12,
                     SDL_Color{168,242,192,255},true,rtl,false,false);

    const int bar_x=bx+12,bar_y=by+55,bar_w=bw-24,bar_h=11;
    fill(renderer,bar_x,bar_y,bar_w,bar_h,SDL_Color{16,38,52,255});
    const int fw=(bar_w*static_cast<int>(xp_v.progress_pct))/100;
    if(fw>0) {
        const int fx=rtl ? (bar_x+bar_w-fw) : bar_x;
        fill(renderer,fx,bar_y,fw,bar_h,xp_v.leveled_up ? SDL_Color{72,216,148,255} : SDL_Color{84,192,232,255});
        const int tip_x=rtl ? fx : (fx+fw-std::min(3,fw));
        fill(renderer,tip_x,bar_y,std::min(3,fw),bar_h,gold);
    }
    for(const int pct_mark:{25,50,75}) {
        const int tx=bar_x+(bar_w*pct_mark)/100;
        fill(renderer,tx,bar_y+1,1,bar_h-2,SDL_Color{210,228,236,160});
    }
    outline(renderer,{bar_x,bar_y,bar_w,bar_h},bd_col);

    cache.draw_label(renderer,xp_v.progress_bar_label,"Progress",col1_x,by+68,half_w,15,10,paper,true,rtl,false,false);
    cache.draw_label(renderer,xp_v.next_level_hint,"Next Lv Hint",col2_x,by+68,half_w,15,10,gold,false,rtl,false,false);
    if(!xp_v.next_stage_teaser.empty()) {
        const SDL_Color ts_bg=(xp_v.next_stage_kind==ClassicNextStageTeaserKind::campaign_clear) ? SDL_Color{68,52,16,255}
            : (xp_v.next_stage_kind==ClassicNextStageTeaserKind::retry_stage) ? SDL_Color{96,36,32,255}
            : SDL_Color{22,74,56,255};
        const SDL_Color ts_bd=(xp_v.next_stage_kind==ClassicNextStageTeaserKind::campaign_clear) ? gold
            : (xp_v.next_stage_kind==ClassicNextStageTeaserKind::retry_stage) ? SDL_Color{240,152,112,255}
            : SDL_Color{96,214,152,255};
        const SDL_Color ts_fg=(xp_v.next_stage_kind==ClassicNextStageTeaserKind::campaign_clear) ? SDL_Color{255,232,138,255}
            : (xp_v.next_stage_kind==ClassicNextStageTeaserKind::retry_stage) ? SDL_Color{255,222,188,255}
            : SDL_Color{196,255,214,255};
        fill(renderer,bx+12,by+85,bw-24,16,ts_bg);
        outline(renderer,{bx+12,by+85,bw-24,16},ts_bd);
        cache.draw_label(renderer,xp_v.next_stage_teaser,
                         bx+16,by+86,bw-32,14,10,ts_fg,true,rtl,true,false);
    }
}

void draw_sdl_goal_log_strip(SDL_Renderer* renderer,ClassicSdlRenderCache& cache,
                             const ClassicMatchGoalLogView& glog,int x,int y,int w,int h) {
    if(!glog.active || w<=120 || h<=16)return;
    if(glog.pills.empty()) {
        if(glog.milestone_badges.empty() || w<=120 || h<=14)return;
        const bool g_rtl=glog.right_to_left;
        const std::size_t count=std::min<std::size_t>(glog.milestone_badges.size(),2u);
        constexpr int gap=6;
        const int pill_w=std::min(176,(w-gap*static_cast<int>(count-1u))/static_cast<int>(count));
        const int total_w=pill_w*static_cast<int>(count)+gap*static_cast<int>(count-1u);
        const int start_x=x+(w-total_w)/2;
        for(std::size_t i=0u;i<count;++i) {
            const std::size_t idx=g_rtl ? (count-1u-i) : i;
            const int px=start_x+static_cast<int>(i)*(pill_w+gap);
            fill(renderer,px,y,pill_w,h,SDL_Color{20,76,56,255});
            outline(renderer,{px,y,pill_w,h},gold);
            outline(renderer,{px+2,y+2,pill_w-4,h-4},SDL_Color{104,224,158,255});
            cache.draw_label(renderer,glog.milestone_badges[idx],
                             px+4,y+3,pill_w-8,h-6,11,SDL_Color{255,236,154,255},true,g_rtl,true,false);
        }
        return;
    }
    const bool g_rtl=glog.right_to_left;
    fill(renderer,x,y,w,h,SDL_Color{16,38,52,255});
    outline(renderer,{x,y,w,h},SDL_Color{78,128,148,255});
    constexpr int pad=4,gap=4,hdr_w=50;
    const int hdr_x=g_rtl ? (x+w-pad-hdr_w) : (x+pad);
    fill(renderer,hdr_x,y+3,hdr_w,h-6,SDL_Color{28,58,76,255});
    outline(renderer,{hdr_x,y+3,hdr_w,h-6},gold);
    cache.draw_label(renderer,glog.section_label,"GOALS",hdr_x+2,y+4,hdr_w-4,h-8,10,gold,true,g_rtl,true,false);

    const std::size_t m_count=std::min<std::size_t>(glog.milestone_badges.size(),2u);
    const int m_pill_w=(m_count>0u && w>=420) ? 92 : 0;
    const int m_reserved=m_pill_w>0 ? (static_cast<int>(m_count)*(m_pill_w+gap)) : 0;
    const int area_w=w-pad*2-hdr_w-gap-m_reserved;
    const std::size_t count=std::min<std::size_t>(glog.pills.size(),ClassicMatchGoalLog::kMaxDisplayPills);
    const int pill_w=std::max(46,(area_w-gap*static_cast<int>(count-1u))/static_cast<int>(count));
    for(std::size_t i=0u;i<count;++i) {
        const auto& p=glog.pills[i];
        const int px=g_rtl
            ? (hdr_x-gap-pill_w-static_cast<int>(i)*(pill_w+gap))
            : (hdr_x+hdr_w+gap+static_cast<int>(i)*(pill_w+gap));
        const SDL_Color bg=p.home_scored ? SDL_Color{18,62,84,255} : SDL_Color{74,28,36,255};
        const SDL_Color bd=p.home_scored ? SDL_Color{96,198,242,255} : SDL_Color{236,112,108,255};
        const SDL_Color fg=p.home_scored ? SDL_Color{220,246,255,255} : SDL_Color{255,224,220,255};
        fill(renderer,px,y+3,pill_w,h-6,bg);
        outline(renderer,{px,y+3,pill_w,h-6},bd);
        cache.draw_label(renderer,p.label,px+3,y+4,pill_w-6,h-8,10,fg,true,g_rtl,true,false);
    }
    if(m_pill_w>0) {
        for(std::size_t mi=0u;mi<m_count;++mi) {
            const int mx=g_rtl
                ? (x+pad+static_cast<int>(m_count-1u-mi)*(m_pill_w+gap))
                : (x+w-pad-m_pill_w-static_cast<int>(m_count-1u-mi)*(m_pill_w+gap));
            fill(renderer,mx,y+3,m_pill_w,h-6,SDL_Color{20,76,56,255});
            outline(renderer,{mx,y+3,m_pill_w,h-6},gold);
            cache.draw_label(renderer,glog.milestone_badges[mi],
                             mx+2,y+4,m_pill_w-4,h-8,9,SDL_Color{255,236,154,255},true,g_rtl,true,false);
        }
    }
}

void draw_sdl_clash_actor_box(SDL_Renderer* renderer,ClassicSdlRenderCache& cache,const Match& match,bool rtl,
                              int sx,int clash_y,int side_w,int clash_h,bool is_primary_box,bool port_left,
                              unsigned cache_slot,const std::wstring& badge,const std::wstring* stance,
                              const std::wstring& name,const std::wstring& stats,const ClassicStoryPortraitSlotView& port) {
    const auto* spr=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
    const SDL_Color bg=is_primary_box ? SDL_Color{18,46,66,255} : SDL_Color{56,26,34,255};
    const SDL_Color bd=is_primary_box ? SDL_Color{96,196,246,255} : SDL_Color{236,118,112,255};
    fill(renderer,sx,clash_y,side_w,clash_h,bg);
    outline(renderer,{sx,clash_y,side_w,clash_h},bd);
    constexpr int p_sz=44;
    const int px=port_left ? (sx+5) : (sx+side_w-5-p_sz);
    cache.draw_portrait_surface(
        renderer,cache_slot,
        match.story.render_portrait_surface(port,ClassicPixelFormat::bgra8888,2,spr),
        px,clash_y+(stance ? 7 : 6),p_sz);
    const int tx=port_left ? (px+p_sz+7) : (sx+5);
    const int tw=std::max(60,side_w-p_sz-17);
    if(stance) {
        const int st_w=std::min(92,tw/2);
        const int b_w=std::max(40,tw-st_w-4);
        const int b_x=rtl ? (tx+st_w+4) : tx;
        const int st_x=rtl ? tx : (tx+b_w+4);
        cache.draw_label(renderer,badge,is_primary_box ? "Kicker" : "Keeper",
                         b_x,clash_y+5,b_w,14,9,
                         is_primary_box ? SDL_Color{142,218,255,255} : SDL_Color{255,176,168,255},
                         true,rtl,false,false);
        const SDL_Color st_bg=is_primary_box ? SDL_Color{22,74,98,255} : SDL_Color{86,32,40,255};
        const SDL_Color st_bd=is_primary_box ? SDL_Color{96,196,246,255} : SDL_Color{246,118,108,255};
        fill(renderer,st_x,clash_y+4,st_w,14,st_bg);
        outline(renderer,{st_x,clash_y+4,st_w,14},st_bd);
        cache.draw_label(renderer,*stance,is_primary_box ? "READY" : "DIVE",
                         st_x+2,clash_y+4,std::max(8,st_w-4),14,8,paper,true,rtl,true,false);
        cache.draw_label(renderer,name,"Player",tx,clash_y+21,tw,17,11,paper,true,rtl,false,false);
        cache.draw_label(renderer,stats,"Lv Kick",tx,clash_y+40,tw,14,9,gold,false,rtl,false,false);
    } else {
        cache.draw_label(renderer,badge,is_primary_box ? "Carrier" : "Defender",
                         tx,clash_y+4,tw,14,9,
                         is_primary_box ? SDL_Color{142,218,255,255} : SDL_Color{255,176,168,255},
                         true,rtl,false,false);
        cache.draw_label(renderer,name,"Player",tx,clash_y+19,tw,17,11,paper,true,rtl,false,false);
        cache.draw_label(renderer,stats,"Lv Guts",tx,clash_y+38,tw,14,9,gold,false,rtl,false,false);
    }
}

void draw_sdl_pk_pip(SDL_Renderer* renderer,ClassicSdlRenderCache& cache,
                     const ClassicPenaltyScoreboardDecorView* ps_decor,
                     int px_p,int py_p,int pip_s,ClassicPkTallyState tst,bool is_active_slot) {
    const SDL_Color pbg=tst==ClassicPkTallyState::scored ? SDL_Color{22,82,56,255}
                      : (tst==ClassicPkTallyState::missed ? SDL_Color{96,28,34,255} : SDL_Color{22,42,56,255});
    const SDL_Color pbd=(ps_decor && tst==ClassicPkTallyState::pending && is_active_slot) ? gold
                      : (tst==ClassicPkTallyState::scored ? SDL_Color{96,224,152,255}
                      : (tst==ClassicPkTallyState::missed ? SDL_Color{240,108,104,255} : SDL_Color{84,124,144,255}));
    const SDL_Color pfg=tst==ClassicPkTallyState::scored ? SDL_Color{190,255,212,255}
                      : (tst==ClassicPkTallyState::missed ? SDL_Color{255,196,196,255}
                      : ((ps_decor && is_active_slot) ? gold : SDL_Color{165,192,204,255}));
    fill(renderer,px_p,py_p,pip_s,pip_s,pbg);
    outline(renderer,{px_p,py_p,pip_s,pip_s},pbd);
    if(ps_decor && tst==ClassicPkTallyState::scored) {
        disc(renderer,px_p+pip_s/2,py_p+pip_s/2,6,pfg);
        disc(renderer,px_p+pip_s/2,py_p+pip_s/2,2,pbg);
    } else if(ps_decor && tst==ClassicPkTallyState::pending && is_active_slot) {
        cache.draw_label(renderer,ps_decor->active_pip_glyph,".",
                         px_p+1,py_p+1,pip_s-2,pip_s-2,13,pfg,true,false,true,false);
    } else {
        const wchar_t wdot_buf[2]={classic_pk_dot_glyph(tst),L'\0'};
        const char mark_a[2]={classic_pk_dot_ascii(tst),'\0'};
        cache.draw_label(renderer,std::wstring_view(wdot_buf,1u),mark_a,
                         px_p+1,py_p+1,pip_s-2,pip_s-2,12,pfg,true,false,true,false);
    }
}

ClassicPeriodBannerDecorView make_sdl_pbanner_decor(const Match& match,const MatchRuntimeState& state,
                                                    const PhaseSessionState& session,
                                                    ClassicPeriodBannerPhaseKind pk,bool sample_flag) {
    ClassicPeriodBannerDecorInput pin{};
    pin.phase_kind=pk;
    pin.suppress_extras_on_original_render_check=
        match.extras.render_check_active() &&
        match.extras.difficulty().id==agy::DifficultyProfileId::original;
    pin.preview_sample_stats=sample_flag;
    pin.home_goals=session.score ? session.score->left_goals : match.flow.home_goals;
    pin.away_goals=session.score ? session.score->right_goals : match.flow.away_goals;
    pin.stage0=match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0};
    pin.home_stats=match.stats.teams[0];
    pin.away_stats=match.stats.teams[1];
    compute_classic_team_avg_stamina(state,pin.home_avg_stamina,pin.away_avg_stamina);
    pin.home_set_pieces=(match.stats.teams[0].shots>match.stats.teams[0].shots_on_target)
        ? static_cast<std::uint16_t>(match.stats.teams[0].shots-match.stats.teams[0].shots_on_target)
        : std::uint16_t{0};
    pin.away_set_pieces=(match.stats.teams[1].shots>match.stats.teams[1].shots_on_target)
        ? static_cast<std::uint16_t>(match.stats.teams[1].shots-match.stats.teams[1].shots_on_target)
        : std::uint16_t{0};
    pin.sprite_pack=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
    pin.language=match.language;
    return build_classic_period_banner_decor_view(pin);
}

void draw_sdl_result_and_period_cards(
    SDL_Renderer* renderer,const Match& match,const MatchRuntimeState& state,
    ClassicSdlRenderCache& cache,bool rtl,const SDL_Rect& pitch);
void draw_sdl_duel_and_tactic_cards(
    SDL_Renderer* renderer,const Match& match,bool paused,const MatchRuntimeState& state,
    ClassicSdlRenderCache& cache,bool rtl,const SDL_Rect& pitch);
void draw_sdl_story_and_intro_cards(
    SDL_Renderer* renderer,const Match& match,const MatchRuntimeState& state,
    ClassicSdlRenderCache& cache,bool rtl,const SDL_Rect& pitch);
bool draw_sdl_frontend_and_modals(
    SDL_Renderer* renderer,int width,const Match& match,bool paused,const std::string& message,
    ClassicSdlRenderCache& cache,const MatchRuntimeState& state,bool rtl,bool rebirth_fx,
    const SDL_Rect& pitch,bool ct2_viewport_active);
bool draw_sdl_replay_and_pause_modals(
    SDL_Renderer* renderer,int width,const Match& match,bool paused,const std::string& message,
    ClassicSdlRenderCache& cache,const MatchRuntimeState& state,bool rtl,bool rebirth_fx,
    const SDL_Rect& pitch,bool ct2_viewport_active);

void draw(SDL_Renderer* renderer,int width,const Match& match,bool paused,const std::string& message,bool recording,
          ClassicSdlRenderCache& cache,ClassicSdlDrawLayer layer=ClassicSdlDrawLayer::all) {
    const auto& state=(match.extras.replay_theater().active() && match.extras.replay_theater().displayed_state())
        ? *match.extras.replay_theater().displayed_state()
        : match.view_state();
    const auto& session=state.session;
    const auto& field=session.current.field;
#ifdef _WIN32
    cache.active_language=match.language;
#endif
    const auto chrome=classic_chrome_text(match.language);
    const auto panel=panel_for(match);
    const bool rtl=panel.right_to_left;
    const auto story_fx=match.story.current_screen_fx();
    const auto cutin_fx=match.duel_cutin.current_screen_fx();
    const bool rebirth_fx=match.extras.difficulty().id!=agy::DifficultyProfileId::original;
    const auto sgeo=compute_classic_widescreen_stage_geometry(width,rtl,rebirth_fx);
    const int margin=sgeo.margin,gutter=sgeo.gutter,sidebar_width=sgeo.sidebar_w;
    const int pitch_width=sgeo.pitch_w;
    const auto fshake=compute_classic_foundation_camera_shake(
        match.foundation,match.extras.render_check_active());
    const int shake_x=story_fx.shake_active() ? story_fx.shake_offset_x
        : (cutin_fx.shake_active() ? cutin_fx.shake_offset_x : fshake.offset_x);
    const int shake_y=story_fx.shake_active() ? story_fx.shake_offset_y
        : (cutin_fx.shake_active() ? cutin_fx.shake_offset_y : fshake.offset_y);
    const SDL_Rect pitch{sgeo.pitch_x+shake_x,
                         sgeo.pitch_y+shake_y,sgeo.pitch_w,sgeo.pitch_h};
    const int side=sgeo.sidebar_x;
    const ClassicCt2SceneKind ct2_scene=resolve_classic_ct2_scene(
        state,match.ct2_preview_scene,match.ct2_cinematic_enabled,match.story.active());
    const bool ct2_viewport_active=(ct2_scene!=ClassicCt2SceneKind::none) &&
        !(match.extras.render_check_active() &&
          match.extras.difficulty().id==agy::DifficultyProfileId::original &&
          !match.ct2_cinematic_enabled && match.ct2_preview_scene==ClassicCt2SceneKind::none);
    const int ct2_stage_h=(pitch.h*65)/100;
    const SDL_Rect ct2_stage_rect{pitch.x+1,pitch.y+1,pitch.w-2,std::max(60,ct2_stage_h-1)};
    const SDL_Rect ct2_panel_rect{pitch.x+1,pitch.y+ct2_stage_h,pitch.w-2,std::max(60,pitch.h-ct2_stage_h-1)};
    if(layer!=ClassicSdlDrawLayer::ui_and_modals_only) {
    SDL_SetRenderDrawColor(renderer,230,236,224,255);
    SDL_RenderClear(renderer);
    fill(renderer,0,0,width,110,ink);
    cache.draw_label(renderer,chrome.game_title,"Classic",rtl ? (width-380) : 26,18,354,42,30,paper,true,rtl,false,false);
    cache.draw_label(renderer,match.playback ? chrome.replay_subtitle : chrome.live_subtitle,
                     match.playback ? "Replay" : "Development match",
                     rtl ? (width-380) : 28,62,354,28,18,paper,false,rtl,false,false);
    if(match.playback && match.playback->legacy_recorded_rules()) {
        cache.draw_label(renderer,
                         classic_ct2_pick(match.language,L"Older recording",L"\u062A\u0633\u062C\u064A\u0644 \u0642\u062F\u064A\u0645",L"\u65E7\u30D0\u30FC\u30B8\u30E7\u30F3\u306E\u8A18\u9332"),
                         "Older recording",
                         rtl ? (width-380) : 28,88,354,20,14,paper,false,rtl,false,false);
    }
    const auto score=classic_score_text(
        session.score ? std::optional{session.score->left_goals} : std::nullopt,
        session.score ? std::optional{session.score->right_goals} : std::nullopt,
        match.language);
    const auto ascii_score=session.score ? std::to_string(session.score->left_goals)+" : "+std::to_string(session.score->right_goals) : "? : ?";
    const auto clock_hud=match.extras.build_clock_hud(state,match.flow,match.language);
    const bool goal_pulse=match.extras.goal_fx().active();
    const SDL_Color pulse_col=(match.extras.goal_fx().border_pulse_phase()==0u) ? gold : SDL_Color{255,248,192,255};
    if(goal_pulse) {
        fill(renderer,0,106,width,4,pulse_col);
        outline(renderer,{width/2-86,26,172,52},pulse_col);
        const auto gflash=build_classic_scoreboard_goal_flash(
            state,true,match.extras.goal_fx().border_pulse_phase(),
            match.language,match.mod_manager.name_overrides(match.language));
        const auto glay=compute_classic_scoreboard_flash_layout(width/2-80,30,160,46,110);
        const SDL_Color fbg=(gflash.pulse_phase==0u) ? SDL_Color{156,34,38,255} : SDL_Color{212,148,32,255};
        const SDL_Color ffg=(gflash.pulse_phase==0u) ? SDL_Color{255,238,176,255} : ink;
        fill(renderer,glay.shimmer_left.x,glay.shimmer_left.y,glay.shimmer_left.w,glay.shimmer_left.h,pulse_col);
        fill(renderer,glay.shimmer_right.x,glay.shimmer_right.y,glay.shimmer_right.w,glay.shimmer_right.h,pulse_col);
        fill(renderer,glay.badge_rect.x,glay.badge_rect.y,glay.badge_rect.w,glay.badge_rect.h,fbg);
        outline(renderer,{glay.badge_rect.x,glay.badge_rect.y,glay.badge_rect.w,glay.badge_rect.h},pulse_col);
        cache.draw_label(renderer,gflash.flash_badge,"GOAL!!",
                         glay.badge_rect.x+3,glay.badge_rect.y+1,glay.badge_rect.w-6,glay.badge_rect.h-2,10,ffg,true,rtl,true,false);
        fill(renderer,glay.ribbon_rect.x,glay.ribbon_rect.y,glay.ribbon_rect.w,glay.ribbon_rect.h,SDL_Color{18,46,64,255});
        outline(renderer,{glay.ribbon_rect.x,glay.ribbon_rect.y,glay.ribbon_rect.w,glay.ribbon_rect.h},pulse_col);
        cache.draw_label(renderer,gflash.scorer_ribbon,
                         glay.ribbon_rect.x+6,glay.ribbon_rect.y+2,glay.ribbon_rect.w-12,glay.ribbon_rect.h-4,11,pulse_col,true,rtl,true,false);
    }
    if(rebirth_fx && !goal_pulse) {
        fill(renderer,rtl ? (width-3) : 0,0,3,108,gold);
        fill(renderer,0,108,width,2,gold);
    }
    cache.draw_label(renderer,score,ascii_score,width/2-80,30,160,46,32,goal_pulse ? gold : paper,true,rtl,true,false);
    const auto audio_pill=match.extras.build_audio_status_pill(match.audio_mixer,match.language);
    if(audio_pill.active) {
        const int mp_x=width/2-64;
        fill(renderer,mp_x,80,128,22,SDL_Color{132,32,36,255});
        outline(renderer,{mp_x,80,128,22},gold);
        cache.draw_label(renderer,audio_pill.label,"Muted",mp_x+6,82,116,18,12,gold,true,rtl,true,false);
    }
    if(!clock_hud.period_phase_label.empty()) {
        const int ph_w=118;
        const int ph_x=rtl ? (width/2-84-ph_w) : (width/2+84);
        const SDL_Color ph_bg=(clock_hud.shootout || clock_hud.added_or_ot) ? SDL_Color{132,32,36,255} : SDL_Color{24,56,74,255};
        fill(renderer,ph_x,28,ph_w,24,ph_bg);
        outline(renderer,{ph_x,28,ph_w,24},gold);
        cache.draw_label(renderer,clock_hud.period_phase_label,"1ST HALF",ph_x+6,30,ph_w-12,20,12,gold,true,rtl,true,true);
        if(clock_hud.tie_breaker_active && !clock_hud.tie_breaker_label.empty()) {
            fill(renderer,ph_x,56,ph_w,22,SDL_Color{68,52,16,255});
            outline(renderer,{ph_x,56,ph_w,22},gold);
            cache.draw_label(renderer,clock_hud.tie_breaker_label,"TIE-BREAKER",ph_x+6,58,ph_w-12,18,11,SDL_Color{255,232,138,255},true,rtl,true,true);
        }
    }
    const bool show_clock_pill=clock_hud.urgent || clock_hud.added_or_ot || clock_hud.shootout;
    if(show_clock_pill) {
        const int pill_x=rtl ? 20 : (width-272),pill_w=252;
        const SDL_Color pill_bg=(clock_hud.urgent || clock_hud.shootout) ? SDL_Color{132,32,36,255} : SDL_Color{132,84,20,255};
        fill(renderer,pill_x,30,pill_w,44,pill_bg);
        outline(renderer,{pill_x,30,pill_w,44},gold);
        if(!clock_hud.badge_label.empty()) {
            cache.draw_label(renderer,clock_hud.badge_label,"URGENT",pill_x+8,78,pill_w-16,20,12,gold,true,rtl,true,false);
        }
    }
    auto clock_session=session;
    if(match.extras.preview_urgent_clock())clock_session.current.clock.remaining=clock_hud.remaining;
    const auto wclock=classic_hud_clock_wide(clock_session,match.language);
    cache.draw_label(renderer,wclock,"Clock "+std::to_string(clock_hud.remaining),
                     rtl ? 26 : (width-266),36,240,34,20,paper,true,rtl,show_clock_pill,false);

    if(ct2_viewport_active) {
        fill(renderer,pitch.x,pitch.y,pitch.w,pitch.h,SDL_Color{8,20,60,255});
        outline(renderer,pitch,paper);
        ClassicCt2StageInput ct2_in{};
        ct2_in.scene=ct2_scene;
        ct2_in.right_to_left=rtl;
        ct2_in.home_possession=(field.side==0u);
        ct2_in.stage0=match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0};
        ct2_in.anim_tick=match.sprite_anim_tick;
        ct2_in.sprite_pack=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
        ct2_in.actor_id=field.ball_owner<22u ? field.ball_owner : std::uint8_t{10u};
        ct2_in.opponent_id=field.side==0u ? std::uint8_t{20u} : std::uint8_t{10u};
        ct2_in.actor_type=field.roster[ct2_in.actor_id].type;
        ct2_in.opponent_type=field.roster[ct2_in.opponent_id].type;
        ct2_in.home_score=session.score ? session.score->left_goals : std::uint8_t{0u};
        ct2_in.away_score=session.score ? session.score->right_goals : std::uint8_t{0u};
        ct2_in.clock_remaining=session.current.clock.remaining;
        const auto ct2_ball=match_ball_view(state);
        ct2_in.ball_x=ct2_ball.x;
        ct2_in.ball_y=ct2_ball.y;
        ct2_in.beat_pending=is_placeholder_presentation_pending(session);
        ct2_in.beat_progress_pct=match.ct2_beat.progress_pct();
        const auto ct2_surf=render_classic_ct2_cinematic_stage(ct2_in);
        if(!ct2_surf.empty()) {
            if(auto* tex=cache.ensure_sprite_texture(renderer,ct2_surf.width,ct2_surf.height)) {
                SDL_UpdateTexture(tex,nullptr,ct2_surf.data(),ct2_surf.stride);
                SDL_RenderCopy(renderer,tex,nullptr,&ct2_stage_rect);
            }
        }
    } else if(match.sprite_renderer) {
        fill(renderer,pitch.x,pitch.y,pitch.w,pitch.h,grass);
        const ClassicViewportAspect aspect=width>1000 ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
        const bool exact_cam=match.extras.render_check_active() ||
            match.extras.difficulty().id==agy::DifficultyProfileId::original;
        try {
            (void)render_classic_host_sprite_surface(
                *match.sprite_renderer,
                match.sprite_surface,
                state,
                aspect,
                match.camera_mode,
                rtl,
                exact_cam,
                match.sprite_anim_tick,
                match.smoothed_follow_x_8_8,
                match.has_smoothed_follow_x,
                ClassicPixelFormat::bgra8888);
            if(auto* tex=cache.ensure_sprite_texture(renderer,match.sprite_surface.width,match.sprite_surface.height)) {
                SDL_UpdateTexture(tex,nullptr,match.sprite_surface.data(),match.sprite_surface.stride);
                const SDL_Rect base_dst{pitch.x+1,pitch.y+1,pitch.w-2,pitch.h-2};
                const auto fframe=compute_classic_foundation_camera_framing(
                    match.foundation,match.extras.render_check_active());
                const auto zrect=compute_classic_zoomed_pitch_rect(
                    ClassicCutInRect{base_dst.x,base_dst.y,base_dst.w,base_dst.h},fframe);
                const bool need_clip=fframe.camera_override_active || fframe.zoom_scale>1.0005f ||
                    fframe.pan_x!=0 || fframe.pan_y!=0;
                const SDL_Rect dst{zrect.x,zrect.y,zrect.w,zrect.h};
                if(need_clip) {
                    SDL_RenderSetClipRect(renderer,&base_dst);
                }
                SDL_RenderCopy(renderer,tex,nullptr,&dst);
                if(need_clip) {
                    SDL_RenderSetClipRect(renderer,nullptr);
                }
            }
        } catch(const std::exception&) {
            // Fall through cleanly with grass background if kit lookup is out of bounds.
        }
        outline(renderer,pitch,paper);
    }
    if(match.extras.goal_fx().active()) {
        const SDL_Color pulse_col=(match.extras.goal_fx().border_pulse_phase()==0u) ? gold : SDL_Color{255,248,192,255};
        outline(renderer,{pitch.x-2,pitch.y-2,pitch.w+4,pitch.h+4},pulse_col);
        outline(renderer,{pitch.x-1,pitch.y-1,pitch.w+2,pitch.h+2},pulse_col);
        outline(renderer,{pitch.x+2,pitch.y+2,pitch.w-4,pitch.h-4},gold);
    } else if(!ct2_viewport_active && !match.sprite_renderer) {
        fill(renderer,pitch.x,pitch.y,pitch.w,pitch.h,grass);
        for(int i=0;i<10;i+=2)
            fill(renderer,pitch.x+i*pitch.w/10,pitch.y,(i+1)*pitch.w/10-i*pitch.w/10,pitch.h,{39,113,77,255});
        outline(renderer,pitch,paper);
        fill(renderer,pitch.x+pitch.w/2,pitch.y,2,pitch.h,paper);
        const int area_w=pitch.w/7,area_h=pitch.h*2/5;
        outline(renderer,{pitch.x,pitch.y+(pitch.h-area_h)/2,area_w,area_h},paper);
        outline(renderer,{pitch.x+pitch.w-area_w,pitch.y+(pitch.h-area_h)/2,area_w,area_h},paper);
        const auto controlled=open_play_player(state);
        for(int ki=0;ki<2;++ki) {
            const std::uint8_t kid=ki==0 ? std::uint8_t{0u} : std::uint8_t{11u};
            const int gx=ki==0 ? 50 : 205;
            const int gy=ki==0 ? static_cast<int>(state.home_keeper_y.value_or(128u)) : 128;
            const SDL_Color kc=ki==0 ? SDL_Color{42,168,128,255} : SDL_Color{190,96,180,255};
            const int sx=sdl_pitch_x(pitch,gx),sy=sdl_pitch_y(pitch,gy);
            if(kid==field.ball_owner)disc(renderer,sx,sy,13,gold);
            disc(renderer,sx,sy,10,kc);
            text(renderer,"GK",sx-6,sy-3,1,paper);
        }
        for(std::uint8_t id=1;id<=21;++id) {
            if(id==11)continue;
            const auto& p=field.motion[field_motion_index(id)];
            const int x=p.x>>8,y=p.y>>8;
            if(x<48 || x>208 || y<80 || y>176)continue;
            const int sx=sdl_pitch_x(pitch,x),sy=sdl_pitch_y(pitch,y);
            if(id==field.ball_owner)disc(renderer,sx,sy,13,gold);
            disc(renderer,sx,sy,10,id<11?home:away);
            const auto number=std::to_string(id);
            text(renderer,number,sx-static_cast<int>(number.size())*3,sy-3,1,ink);
            if(controlled==id)outline(renderer,{sx-16,sy-16,33,33},paper);
        }
        if((session.phase==FieldSessionPhase::ordinary_human_pass_target ||
            (session.phase==FieldSessionPhase::ordinary_pass_defender_compared && session.area_sequence_result==4)) &&
           session.human_pass_cursor) {
            const int cell=*session.human_pass_cursor;
            outline(renderer,{sdl_pitch_x(pitch,cell/12*8+52)-14,sdl_pitch_y(pitch,cell%12*8+84)-14,29,29},gold);
        }
        if((session.phase==FieldSessionPhase::restart_target_poll || session.phase==FieldSessionPhase::restart_target_choice) &&
           !field.side && session.boundary_restart && session.boundary_restart->cursor624) {
            const int cell=*session.boundary_restart->cursor624;
            outline(renderer,{sdl_pitch_x(pitch,cell/12*8+52)-14,sdl_pitch_y(pitch,cell%12*8+84)-14,29,29},gold);
        }
        const auto ball=match_ball_view(state);
        if(ball.x>=48 && ball.x<=208 && ball.y>=80 && ball.y<=176) {
            disc(renderer,sdl_pitch_x(pitch,ball.x),sdl_pitch_y(pitch,ball.y),5,ink);
            disc(renderer,sdl_pitch_x(pitch,ball.x),sdl_pitch_y(pitch,ball.y),3,paper);
        }
    }
    SDL_RenderSetClipRect(renderer,&pitch);
    {
        const auto spsv=build_classic_set_piece_selector_view(state,match.language,match.preview_restart_kind);
        if(!ct2_viewport_active && spsv.active && !match.duel_cutin.active() &&
           !match.extras.preview_action_menu() && !match.extras.preview_pk_shootout() &&
           !match.extras.frontend_active() && !match.extras.mod_browser().active() &&
           !match.extras.save_browser().active() && !match.extras.keybind_help().active() &&
           !match.extras.stats_drawer().active() && !match.extras.settings_card().active() &&
           !match.extras.campaign_loop().intro_active()) {
            SDL_Point pts[2]{};
            const std::uint8_t xs[2]{spsv.from_x,spsv.to_x};
            const std::uint8_t ys[2]{spsv.from_y,spsv.to_y};
            if(match.sprite_renderer) {
                const ClassicViewportSpec spec{
                    width>1000 ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3,
                    match.camera_mode,2,rtl,true,true
                };
                const auto sp_ball=match_ball_view(state);
                const std::uint16_t focus_x_8_8=match.has_smoothed_follow_x
                    ? match.smoothed_follow_x_8_8
                    : ((sp_ball.x>=48u && sp_ball.x<=209u)
                       ? static_cast<std::uint16_t>(static_cast<std::uint16_t>(sp_ball.x)<<8u)
                       : static_cast<std::uint16_t>(128u<<8u));
                const auto vp=ClassicPitchViewport::create(spec,focus_x_8_8);
                for(int k=0;k<2;++k) {
                    const auto pt=vp.project_8_8(static_cast<std::uint16_t>(unsigned(xs[k])<<8u),
                                                 static_cast<std::uint16_t>(unsigned(ys[k])<<8u));
                    pts[k]=SDL_Point{pitch.x+1+pt.x*(pitch.w-2)/std::max(1,vp.canvas_width),
                                     pitch.y+1+pt.y*(pitch.h-2)/std::max(1,vp.canvas_height)};
                }
            } else {
                for(int k=0;k<2;++k)pts[k]=SDL_Point{sdl_pitch_x(pitch,xs[k]),sdl_pitch_y(pitch,ys[k])};
            }
            const SDL_Point p0=pts[0],p1=pts[1];
            const int ctrl_x=(p0.x+p1.x)/2;
            const int ctrl_y=std::max(pitch.y+18,std::min(p0.y,p1.y)-22);
            for(int s=1;s<=10;++s) {
                const float t=static_cast<float>(s)/11.0f;
                const float u=1.0f-t;
                const int ax=static_cast<int>(u*u*static_cast<float>(p0.x)+2.0f*u*t*static_cast<float>(ctrl_x)+t*t*static_cast<float>(p1.x));
                const int ay=static_cast<int>(u*u*static_cast<float>(p0.y)+2.0f*u*t*static_cast<float>(ctrl_y)+t*t*static_cast<float>(p1.y));
                const SDL_Color dc=(s%2==0) ? gold : SDL_Color{72,224,255,255};
                fill(renderer,ax-2,ay-2,4,4,dc);
            }
            if(p1.x>=pitch.x+14 && p1.x<=pitch.x+pitch.w-14 && p1.y>=pitch.y+14 && p1.y<=pitch.y+pitch.h-14) {
                outline(renderer,{p1.x-19,p1.y-19,38,38},gold);
                outline(renderer,{p1.x-15,p1.y-15,30,30},SDL_Color{72,224,255,255});
                fill(renderer,p1.x-5,p1.y-27,10,2,gold);
                fill(renderer,p1.x-3,p1.y-25,6,2,gold);
                fill(renderer,p1.x-1,p1.y-23,2,2,gold);
            }
        }
    }
    {
        const auto hl=match.extras.pass_target_highlight(state,match.language,match.mod_manager.name_overrides(match.language));
        if(!ct2_viewport_active && hl.active) {
            int sx=pitch.x+pitch.w/2,sy=pitch.y+pitch.h/2;
            if(match.sprite_renderer) {
                const ClassicViewportSpec spec{
                    width>1000 ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3,
                    match.camera_mode,2,rtl,true,true
                };
                const auto ball=match_ball_view(state);
                const std::uint16_t focus_x_8_8=match.has_smoothed_follow_x
                    ? match.smoothed_follow_x_8_8
                    : ((ball.x>=48u && ball.x<=209u)
                       ? static_cast<std::uint16_t>(static_cast<std::uint16_t>(ball.x)<<8u)
                       : static_cast<std::uint16_t>(128u<<8u));
                const auto vp=ClassicPitchViewport::create(spec,focus_x_8_8);
                const auto pt=vp.project_8_8(hl.world_x_8_8,hl.world_y_8_8);
                sx=pitch.x+1+pt.x*(pitch.w-2)/std::max(1,vp.canvas_width);
                sy=pitch.y+1+pt.y*(pitch.h-2)/std::max(1,vp.canvas_height);
            } else {
                sx=sdl_pitch_x(pitch,hl.world_x_8_8>>8u);
                sy=sdl_pitch_y(pitch,hl.world_y_8_8>>8u);
            }
            if(sx>=pitch.x+12 && sx<=pitch.x+pitch.w-12 && sy>=pitch.y+12 && sy<=pitch.y+pitch.h-12) {
                outline(renderer,{sx-21,sy-21,42,42},gold);
                outline(renderer,{sx-20,sy-20,40,40},gold);
                outline(renderer,{sx-16,sy-16,32,32},SDL_Color{72,224,255,255});
                fill(renderer,sx-6,sy-30,12,3,gold);
                fill(renderer,sx-4,sy-27,8,3,gold);
                fill(renderer,sx-2,sy-24,4,3,gold);
            }
            if(!hl.receiver_badge.empty()) {
                const int bw=std::min(300,pitch.w-24),bh=26;
                const int bx=rtl ? (pitch.x+pitch.w-bw-12) : (pitch.x+12);
                const int by=pitch.y+pitch.h-bh-10;
                fill(renderer,bx,by,bw,bh,ink);
                outline(renderer,{bx,by,bw,bh},gold);
                cache.draw_label(renderer,hl.receiver_badge,"Pass Target",bx+8,by+3,bw-16,20,13,gold,true,rtl,true,false);
            }
        }
    }
    {
        const auto halo=build_classic_boss_carrier_halo_view(
            match.foundation,state,match.language,rebirth_fx,match.extras.goal_fx().active(),
            match.mod_manager.name_overrides(match.language));
        if(!ct2_viewport_active && halo.active && !match.extras.frontend_active() && !match.extras.mod_browser().active() &&
           !match.extras.save_browser().active() && !match.extras.keybind_help().active() &&
           !match.extras.stats_drawer().active() && !match.extras.settings_card().active() &&
           !match.extras.campaign_loop().intro_active()) {
            if(halo.has_player_halo) {
                const ClassicCutInRect base_box{pitch.x+1,pitch.y+1,pitch.w-2,pitch.h-2};
                const auto hframe=compute_classic_foundation_camera_framing(
                    match.foundation,match.extras.render_check_active());
                const auto hrect=compute_classic_zoomed_pitch_rect(base_box,hframe);
                int hx=hrect.x+hrect.w/2,hy=hrect.y+hrect.h/2;
                if(match.sprite_renderer) {
                    const ClassicViewportSpec spec{
                        width>1000 ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3,
                        match.camera_mode,2,rtl,false,true
                    };
                    const auto vp=ClassicPitchViewport::create(spec);
                    const auto pt=vp.project_8_8(halo.world_x_8_8,halo.world_y_8_8);
                    hx=hrect.x+pt.x*hrect.w/std::max(1,vp.canvas_width);
                    hy=hrect.y+pt.y*hrect.h/std::max(1,vp.canvas_height);
                } else {
                    const int ox=static_cast<int>(halo.world_x_8_8>>8u);
                    const int oy=static_cast<int>(halo.world_y_8_8>>8u);
                    hx=hrect.x+(ox-48)*hrect.w/160;
                    hy=hrect.y+(oy-80)*hrect.h/96;
                }
                if(hx>=pitch.x+14 && hx<=pitch.x+pitch.w-14 && hy>=pitch.y+18 && hy<=pitch.y+pitch.h-14) {
                    const SDL_Color pcol{halo.primary_color.r,halo.primary_color.g,halo.primary_color.b,255};
                    const SDL_Color scol{halo.secondary_color.r,halo.secondary_color.g,halo.secondary_color.b,255};
                    outline(renderer,{hx-20,hy-20,40,40},pcol);
                    outline(renderer,{hx-17,hy-17,34,34},scol);
                    // 3-point stadium crown indicator above carrier
                    fill(renderer,hx-7,hy-26,14,3,gold);
                    fill(renderer,hx-7,hy-29,3,3,gold);
                    fill(renderer,hx-1,hy-30,3,4,gold);
                    fill(renderer,hx+4,hy-29,3,3,gold);
                    const int bw=72,bh=16;
                    const int bx=std::clamp(hx-bw/2,pitch.x+4,pitch.x+pitch.w-bw-4);
                    const int by=std::max(pitch.y+4,hy-48);
                    fill(renderer,bx,by,bw,bh,SDL_Color{22,18,46,255});
                    outline(renderer,{bx,by,bw,bh},pcol);
                    cache.draw_label(renderer,halo.crown_badge,"#"+std::to_string(halo.player_id),
                                     bx+2,by+1,bw-4,bh-2,10,gold,true,rtl,true,false);
                }
            }
            if(!halo.ticker_text.empty() && !match.duel_cutin.active() && !match.story.active() &&
               !match.extras.replay_theater().active()) {
                const bool has_boss_banner=build_classic_boss_moment_banner_view(
                    match.foundation,state,match.language,rebirth_fx,
                    match.mod_manager.name_overrides(match.language)).active;
                const bool top_busy=match.extras.duel_overlay().build_snapshot(state,match.language).active ||
                                    match.extras.build_period_banner(state,match.flow,match.language).active;
                const int tw=std::min(436,pitch.w-32),th=22;
                const int tx=pitch.x+(pitch.w-tw)/2;
                const int ty=compute_classic_carrier_halo_ticker_y(
                    pitch.y,pitch.h,th,top_busy,has_boss_banner,64);
                const SDL_Color tbg=halo.goal_mode ? SDL_Color{56,24,36,255} : SDL_Color{22,18,46,255};
                const SDL_Color tbd=halo.goal_mode ? gold : SDL_Color{96,214,255,255};
                fill(renderer,tx,ty,tw,th,tbg);
                outline(renderer,{tx,ty,tw,th},tbd);
                cache.draw_label(renderer,halo.ticker_text,"Rebirth Ticker",
                                 tx+8,ty+2,tw-16,th-4,12,gold,true,rtl,true,false);
            }
        }
    }
    if(!ct2_viewport_active && match.debug_overlay && match.foundation.is_initialized()) {
        const ClassicCutInRect base_box{pitch.x+1,pitch.y+1,pitch.w-2,pitch.h-2};
        const auto zframe=compute_classic_foundation_camera_framing(
            match.foundation,match.extras.render_check_active());
        const auto zrect=compute_classic_zoomed_pitch_rect(base_box,zframe);
        ClassicPitchViewport sprite_vp{};
        bool has_sprite_vp=false;
        if(match.sprite_renderer) {
            const ClassicViewportSpec zspec{
                width>1000 ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3,
                match.camera_mode,2,rtl,false,true
            };
            sprite_vp=ClassicPitchViewport::create(zspec);
            has_sprite_vp=true;
        }
        const auto wireframes=build_classic_pitch_zone_wireframes(
            match.foundation,true,rebirth_fx,zrect,has_sprite_vp ? &sprite_vp : nullptr);
        for(const auto& wf:wireframes) {
            const SDL_Color wcol{wf.color.r,wf.color.g,wf.color.b,255};
            outline(renderer,{wf.rect.x,wf.rect.y,wf.rect.w,wf.rect.h},wcol);
            outline(renderer,{wf.rect.x+1,wf.rect.y+1,std::max(1,wf.rect.w-2),std::max(1,wf.rect.h-2)},
                    SDL_Color{16,32,48,255});
            const std::wstring wid(wf.zone_id.begin(),wf.zone_id.end());
            const int lbl_w=std::min(196,std::max(wf.rect.w-6,static_cast<int>(wf.zone_id.size())*7+14));
            const int lbl_h=14;
            const int raw_x=rtl ? (wf.rect.right()-lbl_w-3) : (wf.rect.x+3);
            const int lbl_x=std::clamp(raw_x,zrect.x+3,std::max(zrect.x+3,zrect.right()-lbl_w-3));
            const int lbl_y=wf.rect.y+3;
            fill(renderer,lbl_x,lbl_y,lbl_w,lbl_h,SDL_Color{12,24,36,220});
            outline(renderer,{lbl_x,lbl_y,lbl_w,lbl_h},wcol);
            cache.draw_label(renderer,wid,wf.zone_id,
                             lbl_x+3,lbl_y+1,lbl_w-6,lbl_h-2,9,wcol,true,false,false,false);
        }
    }
    if(!ct2_viewport_active &&
       !match.extras.preview_story_cutscene() &&
       !match.extras.campaign_loop().intro_active() &&
       !match.story.active() &&
       !match.extras.frontend_active() &&
       !match.codex_open &&
       !tactics_active(match) &&
       !match.extras.preview_tactics() &&
       !match.extras.preview_subs() &&
       !match.extras.save_browser().active() &&
       !match.extras.replay_theater().active() &&
       !match.extras.settings_card().active() &&
       !match.extras.keybind_help().active() &&
       !match.extras.preview_period_banner() &&
       !match.preview_kickoff &&
       !(match.flow.stage==ClassicMatchFlowStage::finished ||
         session.phase==FieldSessionPhase::match_result_pending ||
         match.preview_result_xp)) {
        const auto radar=match.extras.build_radar_minimap_view(state,match.language,match.mod_manager.name_overrides(match.language));
        constexpr int rw=176,rh=48;
        const int rx=rtl ? (pitch.x+10) : (pitch.x+pitch.w-rw-10);
        const int ry=pitch.y+pitch.h-rh-6;
        fill(renderer,rx,ry,rw,rh,SDL_Color{12,36,28,255});
        outline(renderer,{rx,ry,rw,rh},SDL_Color{216,232,224,255});
        const int ix=rx+6,iy=ry+4,iw=rw-12,ih=rh-8;
        fill(renderer,rx+rw/2,ry+1,1,rh-2,SDL_Color{152,190,168,255});
        outline(renderer,{rx+rw/2-7,ry+rh/2-7,14,14},SDL_Color{130,170,148,255});
        outline(renderer,{rx+1,ry+rh/2-11,13,22},SDL_Color{152,190,168,255});
        outline(renderer,{rx+rw-14,ry+rh/2-11,13,22},SDL_Color{152,190,168,255});
        fill(renderer,rx+1,ry+rh/2-6,3,12,paper);
        fill(renderer,rx+rw-4,ry+rh/2-6,3,12,paper);
        if(radar.carrier_index && radar.pass_target_index && *radar.carrier_index!=*radar.pass_target_index) {
            const int cx=ix+(static_cast<int>(radar.markers[*radar.carrier_index].norm_x_permille)*iw)/1000;
            const int cy=iy+(static_cast<int>(radar.markers[*radar.carrier_index].norm_y_permille)*ih)/1000;
            const int tx=ix+(static_cast<int>(radar.markers[*radar.pass_target_index].norm_x_permille)*iw)/1000;
            const int ty=iy+(static_cast<int>(radar.markers[*radar.pass_target_index].norm_y_permille)*ih)/1000;
            SDL_SetRenderDrawColor(renderer,72,232,255,255);
            SDL_RenderDrawLine(renderer,cx,cy,tx,ty);
        }
        for(const auto& m:radar.markers) {
            const int mx=ix+(static_cast<int>(m.norm_x_permille)*iw)/1000;
            const int my=iy+(static_cast<int>(m.norm_y_permille)*ih)/1000;
            if(m.is_gk) {
                const SDL_Color gk_c=m.is_home ? SDL_Color{42,218,172,255} : SDL_Color{236,108,206,255};
                fill(renderer,mx-3,my-3,7,7,paper);
                fill(renderer,mx-2,my-2,5,5,gk_c);
            } else {
                const SDL_Color pl_c=m.is_home ? SDL_Color{74,152,240,255} : SDL_Color{232,92,82,255};
                fill(renderer,mx-2,my-2,5,5,pl_c);
            }
            if(m.is_carrier) {
                outline(renderer,{mx-5,my-5,11,11},gold);
                outline(renderer,{mx-4,my-4,9,9},gold);
            }
            if(m.is_pass_target) {
                outline(renderer,{mx-6,my-6,13,13},SDL_Color{72,232,255,255});
                outline(renderer,{mx-7,my-7,15,15},gold);
            }
        }
        if(radar.has_ball) {
            const int bx=ix+(static_cast<int>(radar.ball_x_permille)*iw)/1000;
            const int by=iy+(static_cast<int>(radar.ball_y_permille)*ih)/1000;
            fill(renderer,bx-3,by-3,7,7,ink);
            fill(renderer,bx-2,by-2,5,5,SDL_Color{255,255,255,255});
        }
    }
    SDL_RenderSetClipRect(renderer,nullptr);
    }
    if(layer==ClassicSdlDrawLayer::world_only)return;
    if(ct2_viewport_active) {
        const auto pview=build_classic_ct2_bottom_panel_view(
            state,ct2_scene,match.language,
            match.sprite_renderer ? &*match.sprite_renderer : nullptr,
            match.mod_manager.name_overrides(match.language));
        if(pview.active) {
            const int px0=ct2_panel_rect.x,py0=ct2_panel_rect.y,pw=ct2_panel_rect.w,ph=ct2_panel_rect.h;
            fill(renderer,px0,py0,pw,ph,SDL_Color{6,14,42,255});
            fill(renderer,px0,py0,pw,2,paper);
            const int rad_w=std::max(140,(pw*34)/100);
            const int cmd_w=std::max(200,pw-rad_w-6);
            const int rad_x=rtl ? (px0+pw-rad_w-2) : (px0+2);
            const int cmd_x=rtl ? (px0+2) : (rad_x+rad_w+4);
            const int box_y=py0+4,box_h=std::max(54,ph-6);

            // Classic Green Tactical Pitch Radar (Left LTR / Right AR RTL).
            fill(renderer,rad_x,box_y,rad_w,box_h,SDL_Color{16,82,42,255});
            for(int si=0;si<6;si+=2) {
                fill(renderer,rad_x+si*rad_w/6,box_y,rad_w/6,box_h,SDL_Color{22,102,52,255});
            }
            outline(renderer,{rad_x,box_y,rad_w,box_h},paper);
            outline(renderer,{rad_x+2,box_y+2,rad_w-4,box_h-4},SDL_Color{176,226,192,255});
            const int rix=rad_x+8,riy=box_y+6,riw=std::max(20,rad_w-16),rih=std::max(16,box_h-12);
            fill(renderer,rad_x+rad_w/2,box_y+3,1,box_h-6,SDL_Color{216,242,224,255});
            outline(renderer,{rad_x+rad_w/2-9,box_y+box_h/2-9,18,18},SDL_Color{202,236,214,255});
            outline(renderer,{rad_x+3,box_y+box_h/2-14,14,28},SDL_Color{202,236,214,255});
            outline(renderer,{rad_x+rad_w-17,box_y+box_h/2-14,14,28},SDL_Color{202,236,214,255});
            for(std::size_t mi=0u;mi<pview.radar_marker_count;++mi) {
                const auto& m=pview.radar_markers[mi];
                const int mx=rix+(static_cast<int>(m.norm_x)*riw)/1000;
                const int my=riy+(static_cast<int>(m.norm_y)*rih)/1000;
                const SDL_Color mc=m.is_gk
                    ? (m.is_home ? SDL_Color{56,232,172,255} : SDL_Color{244,126,214,255})
                    : (m.is_home ? SDL_Color{64,162,255,255} : SDL_Color{242,84,78,255});
                fill(renderer,mx-2,my-2,5,5,mc);
                if(m.is_carrier) {
                    outline(renderer,{mx-4,my-4,9,9},gold);
                }
            }
            if(pview.has_ball) {
                const int bx=rix+(static_cast<int>(pview.ball_x)*riw)/1000;
                const int by=riy+(static_cast<int>(pview.ball_y)*rih)/1000;
                fill(renderer,bx-3,by-3,7,7,ink);
                fill(renderer,bx-2,by-2,5,5,SDL_Color{255,255,255,255});
            }

            // Authentic Royal-Blue NES Double-Bordered Command & Play-by-Play Commentary Box.
            const SDL_Color nes_blue{12,44,140,255};
            const SDL_Color nes_dark{8,24,84,255};
            fill(renderer,cmd_x,box_y,cmd_w,box_h,nes_blue);
            outline(renderer,{cmd_x,box_y,cmd_w,box_h},paper);
            outline(renderer,{cmd_x+1,box_y+1,cmd_w-2,box_h-2},paper);
            outline(renderer,{cmd_x+2,box_y+2,cmd_w-4,box_h-4},nes_dark);
            outline(renderer,{cmd_x+3,box_y+3,cmd_w-6,box_h-6},paper);

            // Top player / LV / GUTS header row.
            const int hdr_y=box_y+6;
            const int kx=rtl ? (cmd_x+cmd_w-22) : (cmd_x+8);
            fill(renderer,kx,hdr_y+1,10,13,SDL_Color{pview.actor_kit.jersey_primary.r,pview.actor_kit.jersey_primary.g,pview.actor_kit.jersey_primary.b,255});
            fill(renderer,kx+10,hdr_y+1,4,13,SDL_Color{pview.actor_kit.jersey_secondary.r,pview.actor_kit.jersey_secondary.g,pview.actor_kit.jersey_secondary.b,255});
            outline(renderer,{kx,hdr_y+1,14,13},paper);
            constexpr int chip_w=108;
            const int chip_x=rtl ? (cmd_x+8) : (cmd_x+cmd_w-8-chip_w);
            fill(renderer,chip_x,hdr_y,chip_w,16,nes_dark);
            outline(renderer,{chip_x,hdr_y,chip_w,16},gold);
            cache.draw_label(renderer,pview.mode_chip,
                             chip_x+3,hdr_y+1,chip_w-6,14,9,gold,true,rtl,true,false);
            const int info_x=rtl ? (chip_x+chip_w+6) : (kx+18);
            const int info_w=std::max(100,cmd_w-38-chip_w);
            cache.draw_label(renderer,pview.actor_name+L"  \u00B7  "+pview.lv_guts_badge,
                             ascii_text(pview.actor_name),
                             info_x,hdr_y,info_w,16,11,paper,true,rtl,false,false);

            // 4-Command CT2 NES Action Grid (RTL-mirrored in Arabic).
            const int grid_y=box_y+26,grid_h=22,gap=4;
            const int cell_w=(cmd_w-16-gap*3)/4;
            for(std::size_t ci=0u;ci<4u;++ci) {
                const std::size_t li=rtl ? (3u-ci) : ci;
                const bool sel=(li==pview.selected_cmd);
                const int cx=cmd_x+8+static_cast<int>(ci)*(cell_w+gap);
                fill(renderer,cx,grid_y,cell_w,grid_h,sel ? SDL_Color{28,78,206,255} : nes_dark);
                outline(renderer,{cx,grid_y,cell_w,grid_h},sel ? gold : SDL_Color{156,192,248,255});
                std::wstring clbl(sel ? L"\u25B6 " : L"");
                clbl.append(pview.command_labels[li]);
                cache.draw_label(renderer,clbl,ascii_text(pview.command_labels[li]),
                                 cx+3,grid_y+3,cell_w-6,16,10,sel ? gold : paper,true,rtl,true,false);
            }

            // Separator + 2-Line Play-by-Play Commentary.
            const int rule_y=box_y+52;
            fill(renderer,cmd_x+8,rule_y,cmd_w-16,1,SDL_Color{156,192,248,255});
            const int comm_y=rule_y+4;
            const int comm_h=std::max(16,box_y+box_h-comm_y-4);
            cache.draw_label(renderer,pview.commentary_line1,
                             cmd_x+10,comm_y,cmd_w-20,16,11,paper,true,rtl,false,false);
            if(comm_h>=32) {
                cache.draw_label(renderer,pview.commentary_line2,
                                 cmd_x+10,comm_y+17,cmd_w-20,15,10,SDL_Color{188,224,255,255},false,rtl,false,false);
            }
        }
    }
    const auto lifecycle=classic_lifecycle_text(session,match.language);
    if(!ct2_viewport_active && is_placeholder_presentation_pending(session)) {
        // Explicitly provisional, matching the native Windows client banner.
        const int banner_w=std::min(470,pitch.w-20);
        const int banner_x=pitch.x+(pitch.w-banner_w)/2;
        fill(renderer,banner_x,345,banner_w,70,ink);
        const std::wstring wtitle=lifecycle ? lifecycle->title
            : session.phase==FieldSessionPhase::route1_defender_presentation_pending
                ? std::wstring(classic_banner_text(ClassicBannerKind::defender_placeholder,match.language))
            : session.phase==FieldSessionPhase::goal_celebration_pending ? std::wstring(classic_banner_text(ClassicBannerKind::goal,match.language))
            : session.phase==FieldSessionPhase::keeper_outlet_pending ? std::wstring(classic_action_label(ClassicActionMenuKind::attack,1,match.language))
            : (session.phase>=FieldSessionPhase::goal_kickoff_pending &&
               session.phase<=FieldSessionPhase::kickoff_control_pending)
                ? std::wstring(classic_banner_text(ClassicBannerKind::kickoff,match.language))
            : std::wstring(classic_banner_text(ClassicBannerKind::shot_placeholder,match.language));
        const std::string ascii_title=lifecycle ? (match.language==ClassicLanguage::english ? ascii_text(lifecycle->title) : "Classic event") : "Classic event";
        cache.draw_label(renderer,wtitle,ascii_title,banner_x+12,354,banner_w-24,32,20,paper,true,rtl,!rtl,false);
        cache.draw_label(renderer,chrome.placeholder_Subline,"Original animation and timing pending",
                         banner_x+12,388,banner_w-24,22,13,paper,false,rtl,!rtl,false);
    }
    const auto sbv=tactics_active(match)
        ? ClassicActionSidebarCardView{}
        : build_classic_action_sidebar_card_view(
            state,match.content,match.language,
            match.extras.preview_action_menu(),match.preview_special_picker);
    const auto spsv_sb=(!tactics_active(match) && !sbv.active)
        ? build_classic_set_piece_selector_view(state,match.language,match.preview_restart_kind)
        : ClassicSetPieceSelectorView{};
    const std::wstring& effective_panel_title=sbv.active
        ? sbv.header_title
        : (spsv_sb.active ? spsv_sb.type_badge : panel.title);
    const std::string effective_panel_ascii=sbv.active
        ? ascii_text(sbv.header_title)
        : (spsv_sb.active ? ascii_text(spsv_sb.type_badge) : panel.ascii_title);
    const auto restart_pill=match.extras.build_set_piece_restart_pill(state,match.flow,match.language);
    if(restart_pill.active) {
        constexpr int rp_w=104,rp_h=22;
        const int rp_x=rtl ? side : (side+sidebar_width-rp_w);
        const int pt_x=rtl ? (side+rp_w+6) : side;
        const SDL_Color rp_bg=(restart_pill.kind==ClassicRestartPillKind::kickoff) ? SDL_Color{22,82,56,255}
            : (restart_pill.kind==ClassicRestartPillKind::penalty) ? SDL_Color{118,28,36,255}
            : (restart_pill.kind==ClassicRestartPillKind::corner || restart_pill.kind==ClassicRestartPillKind::free_kick)
                ? SDL_Color{96,68,20,255} : SDL_Color{20,62,86,255};
        const SDL_Color rp_fg=(restart_pill.kind==ClassicRestartPillKind::kickoff) ? SDL_Color{178,248,204,255}
            : (restart_pill.kind==ClassicRestartPillKind::goal_kick || restart_pill.kind==ClassicRestartPillKind::throw_in)
                ? SDL_Color{166,236,248,255} : gold;
        fill(renderer,rp_x,152,rp_w,rp_h,rp_bg);
        outline(renderer,{rp_x,152,rp_w,rp_h},rp_fg);
        cache.draw_label(renderer,restart_pill.label,
                         rp_x+3,154,rp_w-6,18,11,rp_fg,true,rtl,true,false);
        cache.draw_label(renderer,effective_panel_title,effective_panel_ascii,pt_x,148,sidebar_width-rp_w-6,38,20,ink,true,rtl,false,true);
    } else {
        cache.draw_label(renderer,effective_panel_title,effective_panel_ascii,side,148,sidebar_width,38,22,ink,true,rtl,false,true);
    }
    const bool modal_suppresses_rail=
        match.extras.settings_card().active() ||
        match.extras.keybind_help().active() ||
        match.extras.save_browser().active() ||
        match.extras.replay_theater().active() ||
        match.extras.mod_browser().active();
    ClassicWidescreenDecorInput wdec_in{};
    wdec_in.widescreen=sgeo.widescreen;
    wdec_in.rebirth_enhanced=rebirth_fx || match.mod_manager.has_mod();
    wdec_in.open_play=open_play_player(state).has_value() && !match.extras.frontend_active();
    wdec_in.frontend_active=match.extras.frontend_active();
    wdec_in.suppress_mini_panels=modal_suppresses_rail;
    wdec_in.stage0=match.extras.frontend_active()
        ? match.extras.selected_campaign_stage()
        : (match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0});
    wdec_in.difficulty_id=match.extras.difficulty().id;
    wdec_in.difficulty_label=match.extras.difficulty_badge(match.language);
    wdec_in.shader_label=match.extras.shader_label(match.language);
    wdec_in.weather_kind=match.foundation.is_initialized()
        ? match.foundation.ecs().weather_state().kind
        : StadiumWeatherKind::clear;
    wdec_in.sprite_pack=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
    wdec_in.language=match.language;
    const auto wdec=build_classic_widescreen_decor_view(wdec_in);
    if(sbv.active) {
        const int ctx_y=186,ctx_h=24;
        const SDL_Color ctx_bd=(sbv.mode==ClassicActionSidebarMode::special_move_picker)
            ? gold : SDL_Color{76,128,152,255};
        fill(renderer,side,ctx_y,sidebar_width,ctx_h,SDL_Color{16,38,52,255});
        outline(renderer,{side,ctx_y,sidebar_width,ctx_h},ctx_bd);
        constexpr int guts_w=96;
        const int ctx_x=rtl ? (side+guts_w+8) : (side+6);
        const int ctx_w=std::max(100,sidebar_width-guts_w-14);
        const int gx=rtl ? (side+4) : (side+sidebar_width-guts_w-4);
        cache.draw_label(renderer,sbv.pitch_context_pill,
                         ctx_x,ctx_y+3,ctx_w,18,11,
                         (sbv.mode==ClassicActionSidebarMode::special_move_picker) ? gold : SDL_Color{142,218,255,255},
                         true,rtl,false,false);
        fill(renderer,gx,ctx_y+3,guts_w,18,SDL_Color{20,72,54,255});
        outline(renderer,{gx,ctx_y+3,guts_w,18},SDL_Color{96,224,152,255});
        cache.draw_label(renderer,sbv.carrier_guts_badge,
                         gx+3,ctx_y+4,guts_w-6,16,10,SDL_Color{196,255,214,255},true,rtl,true,false);

        constexpr int row_top=216,row_h=26,row_stride=30;
        const std::size_t count=std::min<std::size_t>(sbv.pills.size(),6u);
        for(std::size_t idx=0u;idx<count;++idx) {
            const auto& p=sbv.pills[idx];
            const int ry=row_top+static_cast<int>(idx)*row_stride;
            const SDL_Color rbg=p.selected
                ? (p.affordable ? SDL_Color{26,72,58,255} : SDL_Color{86,28,34,255})
                : (p.is_special ? SDL_Color{46,24,34,255} : SDL_Color{16,38,52,255});
            const SDL_Color rbd=p.selected ? gold
                : (p.is_special ? SDL_Color{214,132,92,255} : SDL_Color{62,102,122,255});
            fill(renderer,side,ry,sidebar_width,row_h,rbg);
            outline(renderer,{side,ry,sidebar_width,row_h},rbd);
            if(p.selected || p.is_special) {
                const int acc_x=rtl ? (side+sidebar_width-4) : (side+1);
                const SDL_Color acc_c=p.selected
                    ? (p.affordable ? gold : SDL_Color{240,108,104,255})
                    : SDL_Color{222,126,72,255};
                fill(renderer,acc_x,ry+1,3,row_h-2,acc_c);
            }
            constexpr int cost_w=82;
            const int lbl_x=rtl ? (side+cost_w+10) : (side+8);
            const int lbl_w=std::max(100,sidebar_width-cost_w-18);
            const int cost_x=rtl ? (side+5) : (side+sidebar_width-cost_w-5);
            const std::wstring row_lbl=(p.selected ? L"\u25B6 " : L"  ")+p.label;
            cache.draw_label(renderer,row_lbl,
                             lbl_x,ry+4,lbl_w,row_h-8,11,p.selected ? gold : paper,p.selected,rtl,false,false);
            const SDL_Color cbg=p.affordable ? SDL_Color{20,66,48,255} : SDL_Color{96,28,34,255};
            const SDL_Color cbd=p.affordable ? SDL_Color{92,208,144,255} : SDL_Color{236,108,104,255};
            const SDL_Color cfg=p.affordable ? SDL_Color{192,252,212,255} : SDL_Color{255,196,196,255};
            fill(renderer,cost_x,ry+3,cost_w,row_h-6,cbg);
            outline(renderer,{cost_x,ry+3,cost_w,row_h-6},cbd);
            cache.draw_label(renderer,p.cost_tag,
                             cost_x+2,ry+4,cost_w-4,row_h-8,9,cfg,true,rtl,true,false);
        }
        const int foot_y=row_top+static_cast<int>(count)*row_stride+2;
        fill(renderer,side,foot_y,sidebar_width,18,SDL_Color{14,32,44,255});
        cache.draw_label(renderer,sbv.footer_hint,
                         side+6,foot_y+1,sidebar_width-12,16,10,SDL_Color{187,212,198,255},false,rtl,true,false);
    } else if(spsv_sb.active) {
        const int ctx_y=186,ctx_h=24;
        fill(renderer,side,ctx_y,sidebar_width,ctx_h,SDL_Color{16,38,52,255});
        outline(renderer,{side,ctx_y,sidebar_width,ctx_h},SDL_Color{96,214,152,255});
        constexpr int own_w=78;
        const int tk_x=rtl ? (side+own_w+8) : (side+6);
        const int tk_w=std::max(110,sidebar_width-own_w-14);
        const int ox=rtl ? (side+4) : (side+sidebar_width-own_w-4);
        cache.draw_label(renderer,spsv_sb.taker_pill,
                         tk_x,ctx_y+3,tk_w,18,11,gold,true,rtl,false,false);
        fill(renderer,ox,ctx_y+3,own_w,18,SDL_Color{22,74,56,255});
        outline(renderer,{ox,ctx_y+3,own_w,18},SDL_Color{96,224,152,255});
        cache.draw_label(renderer,spsv_sb.owner_badge,
                         ox+3,ctx_y+4,own_w-6,16,10,SDL_Color{196,255,214,255},true,rtl,true,false);

        const int box_y=216,box_h=54;
        fill(renderer,side,box_y,sidebar_width,box_h,SDL_Color{16,38,52,255});
        outline(renderer,{side,box_y,sidebar_width,box_h},gold);
        cache.draw_label(renderer,spsv_sb.detail_line,
                         side+8,box_y+5,sidebar_width-16,18,10,paper,false,rtl,false,false);
        fill(renderer,side+6,box_y+28,sidebar_width-12,20,SDL_Color{20,58,76,255});
        outline(renderer,{side+6,box_y+28,sidebar_width-12,20},SDL_Color{96,178,224,255});
        cache.draw_label(renderer,spsv_sb.strategy_pill,
                         side+10,box_y+30,sidebar_width-20,16,10,SDL_Color{187,232,226,255},true,rtl,true,false);
    } else {
        for(std::size_t i=0;i<panel.lines.size() && i<12u;++i) {
            const std::string ascii_line=i<panel.ascii_lines.size() ? panel.ascii_lines[i] : "";
            cache.draw_label(renderer,panel.lines[i],ascii_line,side,192+static_cast<int>(i)*24,sidebar_width,24,16,ink,false,rtl,false,false);
        }
    }
    const auto sp_lp=match.sp_runtime.build_level_panel_view(
        state,match.language,match.sp_runtime.level_panel_pinned());
    if(sp_lp.active && !tactics_active(match) && !sbv.active && !spsv_sb.active && !match.playback) {
        const int ly=std::max(194,192+static_cast<int>(panel.lines.size())*24+8),lh=158;
        fill(renderer,side,ly,sidebar_width,lh,SDL_Color{16,38,52,255});
        outline(renderer,{side,ly,sidebar_width,lh},gold);
        fill(renderer,rtl ? (side+sidebar_width-4) : (side+1),ly+3,3,lh-6,gold);
        constexpr int lv_badge_w=88;
        const int lbx=rtl ? (side+8) : (side+sidebar_width-8-lv_badge_w);
        const int ltx=rtl ? (lbx+lv_badge_w+6) : (side+10);
        const int ltw=std::max(80,sidebar_width-lv_badge_w-24);
        cache.draw_label(renderer,sp_lp.title,
                         ltx,ly+5,ltw,18,11,gold,true,rtl,false,false);
        fill(renderer,lbx,ly+4,lv_badge_w,18,SDL_Color{22,74,56,255});
        outline(renderer,{lbx,ly+4,lv_badge_w,18},SDL_Color{110,235,168,255});
        cache.draw_label(renderer,sp_lp.level_badge,
                         lbx+3,ly+5,lv_badge_w-6,16,10,SDL_Color{196,255,214,255},true,rtl,true,false);
        const int lbar_x=side+10,lbar_w=sidebar_width-20,lbar_y=ly+27,lbar_h=8;
        fill(renderer,lbar_x,lbar_y,lbar_w,lbar_h,SDL_Color{12,28,40,255});
        const int lfw=(lbar_w*static_cast<int>(sp_lp.xp_progress_permille))/1000;
        if(lfw>0) {
            const int lfx=rtl ? (lbar_x+lbar_w-lfw) : lbar_x;
            fill(renderer,lfx,lbar_y,lfw,lbar_h,SDL_Color{72,214,148,255});
        }
        outline(renderer,{lbar_x,lbar_y,lbar_w,lbar_h},SDL_Color{86,148,172,255});
        cache.draw_label(renderer,sp_lp.xp_line,
                         side+10,ly+38,sidebar_width-20,16,10,paper,false,rtl,false,false);
        cache.draw_label(renderer,sp_lp.next_level_line,
                         side+10,ly+56,sidebar_width-20,16,10,SDL_Color{178,228,248,255},false,rtl,false,false);
        for(std::size_t ri=0u;ri<sp_lp.rows.size() && ri<3u;++ri) {
            const int ry=ly+75+static_cast<int>(ri)*20;
            const auto& r=sp_lp.rows[ri];
            fill(renderer,side+8,ry,sidebar_width-16,18,
                 r.highlighted ? SDL_Color{22,68,52,255} : SDL_Color{14,32,44,255});
            outline(renderer,{side+8,ry,sidebar_width-16,18},
                    r.highlighted ? gold : SDL_Color{56,94,116,255});
            const std::wstring row_txt=rtl
                ? (r.value_text+L" : "+r.label)
                : (r.label+L": "+r.value_text);
            cache.draw_label(renderer,row_txt,
                             side+12,ry+2,sidebar_width-24,14,10,r.highlighted ? gold : paper,r.highlighted,rtl,false,false);
        }
        cache.draw_label(renderer,sp_lp.player_line,
                         side+10,ly+137,sidebar_width-20,15,9,SDL_Color{176,204,218,255},false,rtl,true,false);
    }
    if(!sp_lp.active && wdec.active && !tactics_active(match) && !sbv.active && !spsv_sb.active && !match.playback &&
       panel.lines.size()<=2u) {
        const int qy=std::max(194,192+static_cast<int>(panel.lines.size())*24+8),qh=132;
        const SDL_Color qacc{wdec.accent_color.r,wdec.accent_color.g,wdec.accent_color.b,255};
        fill(renderer,side,qy,sidebar_width,qh,SDL_Color{16,38,52,255});
        outline(renderer,{side,qy,sidebar_width,qh},SDL_Color{72,118,144,255});
        const int qew=static_cast<int>(wdec.active_edge_thickness_px);
        const int qex=wdec.active_edge_on_right ? (side+sidebar_width-1-qew) : (side+1);
        fill(renderer,qex,qy+3,qew,qh-6,qacc);

        constexpr int stg_w=124;
        const int sp_x=rtl ? (side+8) : (side+sidebar_width-8-stg_w);
        const int sh_x=rtl ? (sp_x+stg_w+6) : (side+10);
        const int sh_w=std::max(80,sidebar_width-stg_w-24);
        cache.draw_label(renderer,wdec.stage_scout_header,
                         sh_x,qy+5,sh_w,17,10,qacc,true,rtl,false,false);
        fill(renderer,sp_x,qy+4,stg_w,18,SDL_Color{52,46,20,255});
        outline(renderer,{sp_x,qy+4,stg_w,18},gold);
        cache.draw_label(renderer,wdec.stage_pill,
                         sp_x+3,qy+5,stg_w-6,16,9,gold,true,rtl,true,false);
        fill(renderer,side+8,qy+25,sidebar_width-16,1,SDL_Color{56,94,116,255});

        draw_sdl_kit_chip(renderer,side+10,qy+33,10,6,13,wdec.display_left_kit,paper);
        draw_sdl_kit_chip(renderer,side+sidebar_width-26,qy+33,10,6,13,wdec.display_right_kit,paper);
        fill(renderer,side+34,qy+30,sidebar_width-68,20,SDL_Color{20,68,54,255});
        outline(renderer,{side+34,qy+30,sidebar_width-68,20},SDL_Color{96,214,152,255});
        cache.draw_label(renderer,wdec.keeper_scout_badge,
                         side+38,qy+32,sidebar_width-76,16,10,SDL_Color{192,250,214,255},true,rtl,true,false);

        const int pgap=6,pw=(sidebar_width-20-pgap)/2;
        const int df_x=rtl ? (side+10+pw+pgap) : (side+10);
        const int fx_x=rtl ? (side+10) : (side+10+pw+pgap);
        fill(renderer,df_x,qy+57,pw,20,SDL_Color{48,42,18,255});
        outline(renderer,{df_x,qy+57,pw,20},gold);
        cache.draw_label(renderer,wdec.difficulty_pill,
                         df_x+3,qy+59,pw-6,16,9,gold,true,rtl,true,false);
        fill(renderer,fx_x,qy+57,pw,20,SDL_Color{20,46,66,255});
        outline(renderer,{fx_x,qy+57,pw,20},SDL_Color{96,178,214,255});
        cache.draw_label(renderer,wdec.fx_env_chip,
                         fx_x+3,qy+59,pw-6,16,9,SDL_Color{188,236,252,255},true,rtl,true,false);

        fill(renderer,side+10,qy+84,sidebar_width-20,38,SDL_Color{12,28,40,255});
        outline(renderer,{side+10,qy+84,sidebar_width-20,38},SDL_Color{52,88,108,255});
        cache.draw_label(renderer,wdec.context_pill,
                         side+14,qy+88,sidebar_width-28,30,9,paper,false,rtl,true,true);
    }
    if(tactics_active(match)) {
        const int my=std::max(336,192+static_cast<int>(panel.lines.size())*24+10);
        const int mh=92;
        fill(renderer,side,my,sidebar_width,mh,SDL_Color{16,40,52,255});
        outline(renderer,{side,my,sidebar_width,mh},ink);
        const int p_w=std::max(140,sidebar_width-92),p_h=78;
        const int p_x=rtl ? (side+6) : (side+sidebar_width-p_w-6);
        const int p_y=my+7;
        const int info_x=rtl ? (p_x+p_w+6) : (side+6);
        const int info_w=sidebar_width-p_w-18;
        fill(renderer,p_x,p_y,p_w,p_h,grass);
        outline(renderer,{p_x,p_y,p_w,p_h},paper);
        fill(renderer,p_x+p_w/2,p_y+1,1,p_h-2,SDL_Color{190,224,204,255});
        outline(renderer,{p_x+1,p_y+p_h/4,20,p_h/2},SDL_Color{190,224,204,255});
        outline(renderer,{p_x+p_w-21,p_y+p_h/4,20,p_h/2},SDL_Color{190,224,204,255});
        const std::uint8_t form=(match.tactics_ui.formation<4u) ? match.tactics_ui.formation : field.teams[0].formation;
        const std::uint8_t hi_slot=(match.tactics_ui.tab==ClassicTacticsTab::outfield_swap ||
                                    match.tactics_ui.tab==ClassicTacticsTab::substitution)
            ? match.tactics_ui.cursor_slot
            : (field.ball_owner<=10u ? field.ball_owner : std::uint8_t{10});
        const auto& dots=classic_formation_diagram_dots(form,rtl);
        const auto kits=resolve_classic_active_team_kits(match.sprite_renderer,state);
        const auto links=build_classic_tactics_formation_links(dots);
        for(const auto& lk:links) {
            const int x0=p_x+4+static_cast<int>(dots[lk.from_index].nx*static_cast<float>(p_w-8));
            const int y0=p_y+4+static_cast<int>(dots[lk.from_index].ny*static_cast<float>(p_h-8));
            const int x1=p_x+4+static_cast<int>(dots[lk.to_index].nx*static_cast<float>(p_w-8));
            const int y1=p_y+4+static_cast<int>(dots[lk.to_index].ny*static_cast<float>(p_h-8));
            if(lk.spine_link)SDL_SetRenderDrawColor(renderer,214,204,132,255);
            else SDL_SetRenderDrawColor(renderer,124,214,176,255);
            SDL_RenderDrawLine(renderer,x0,y0,x1,y1);
        }
        for(const auto& d : dots) {
            const int dx=p_x+4+static_cast<int>(d.nx*static_cast<float>(p_w-8));
            const int dy=p_y+4+static_cast<int>(d.ny*static_cast<float>(p_h-8));
            const bool hi=(d.slot==hi_slot);
            const ClassicRgbaColor kit_fill=d.is_gk ? kits.home.keeper_jersey : kits.home.jersey_primary;
            const ClassicRgbaColor kit_trim=d.is_gk ? kits.home.keeper_accent : kits.home.jersey_secondary;
            disc(renderer,dx,dy,hi ? 7 : 6,hi ? gold : sdl_rgb(kit_trim));
            disc(renderer,dx,dy,hi ? 5 : 4,sdl_rgb(kit_fill));
        }
        cache.draw_label(renderer,classic_ct2_pick(match.language,L"Formation",L"\u0627\u0644\u062E\u0637\u0629",L"\u9663\u5F62"),
                         "Form",info_x,my+16,info_w,18,12,gold,true,rtl,true,false);
        const std::wstring fcode(classic_formation_code_label(form));
        cache.draw_label(renderer,fcode,info_x,my+40,info_w,22,16,paper,true,false,true,false);
        if(match.tactics_ui.tab==ClassicTacticsTab::substitution || match.tactics_ui.tab==ClassicTacticsTab::outfield_swap) {
            const bool is_sub=(match.tactics_ui.tab==ClassicTacticsTab::substitution && match.tactics_ui.selecting_bench);
            const std::uint8_t cand_slot=is_sub
                ? static_cast<std::uint8_t>(match.tactics_ui.bench_cursor)
                : match.tactics_ui.cursor_slot;
            const std::uint8_t base_slot=is_sub
                ? (match.tactics_ui.bench_cursor>=kClassicOutfieldBenchCount ? std::uint8_t{0u} : match.tactics_ui.cursor_slot)
                : (match.tactics_ui.swap_first_slot
                   ? *match.tactics_ui.swap_first_slot
                   : (cand_slot==10u ? std::uint8_t{9u} : std::uint8_t{10u}));
            const auto& b_slot=match.bench.slots[std::min(match.tactics_ui.bench_cursor,kClassicBenchSlotCount-1u)];
            const auto cmp=match.extras.build_match_player_compare(
                state,match.content,cand_slot,is_sub,&b_slot,base_slot,match.language,
                match.mod_manager.name_overrides(match.language));
            const int cy=my+mh+8,ch=114;
            fill(renderer,side,cy,sidebar_width,ch,SDL_Color{16,40,52,255});
            outline(renderer,{side,cy,sidebar_width,ch},gold);
            const int sw=(sidebar_width-16)/3,mw_c=sidebar_width-sw*2-12;
            cache.draw_label(renderer,cmp.display_left.name,"Left",side+4,cy+3,sw,16,11,
                             SDL_Color{142,218,255,255},true,rtl,true,false);
            cache.draw_label(renderer,cmp.title,"COMPARE",side+sw+6,cy+3,mw_c,16,10,gold,true,rtl,true,false);
            cache.draw_label(renderer,cmp.display_right.name,"Right",side+sidebar_width-sw-4,cy+3,sw,16,11,
                             SDL_Color{255,196,136,255},true,rtl,true,false);
            fill(renderer,side+6,cy+21,sidebar_width-12,1,SDL_Color{72,96,112,255});
            const int num_w=48,stat_w=std::max(84,sidebar_width-num_w*3-20);
            for(std::size_t r=0;r<5u;++r) {
                const int ry=cy+24+static_cast<int>(r)*17;
                const auto& row=cmp.rows[r];
                const SDL_Color dcol=row.delta_sign>0
                    ? SDL_Color{110,235,168,255}
                    : (row.delta_sign<0 ? SDL_Color{246,128,112,255} : SDL_Color{187,212,198,255});
                cache.draw_label(renderer,row.left_val_text,
                                 side+4,ry,num_w,15,11,paper,true,false,true,false);
                cache.draw_label(renderer,row.label,"Stat",
                                 side+6+num_w,ry,stat_w,15,11,SDL_Color{187,212,198,255},false,rtl,true,false);
                cache.draw_label(renderer,row.delta_text,
                                 side+8+num_w+stat_w,ry,num_w,15,11,dcol,true,false,true,false);
                cache.draw_label(renderer,row.right_val_text,
                                 side+sidebar_width-4-num_w,ry,num_w,15,11,paper,true,false,true,false);
            }
        }
    }
    if((!paused || match.extras.preview_low_guts()) && !match.playback && !tactics_active(match) &&
       !modal_suppresses_rail && !match.extras.frontend_active()) {
        const auto pid=field.ball_owner<22u ? field.ball_owner : (field.side<22u ? field.side : std::uint8_t{0});
        const auto& p=field.roster[pid];
        const auto sd=match.extras.stamina_display(p.stamina,match.language);
        const auto ccard=match.extras.build_carrier_status_card(state,match.language);
        const int cy=ccard.active ? 414 : 432;
        const int ch=ccard.active ? (sd.low_guts ? 76 : 60) : 58;
        fill(renderer,side,cy,sidebar_width,ch,SDL_Color{252,253,245,255});
        outline(renderer,{side,cy,sidebar_width,ch},sd.low_guts ? away : ink);
        if(sd.low_guts)outline(renderer,{side+1,cy+1,sidebar_width-2,ch-2},away);
        const auto pname=classic_roster_entry_text(pid,classic_player_type_name(p.type,match.language,match.mod_manager.name_overrides(match.language)),match.language);
        cache.draw_label(renderer,pname,"Active Player",side+8,cy+4,sidebar_width-16,20,14,ink,true,rtl,false,false);
        const int bar_w=std::max(80,sidebar_width-96),bar_h=10;
        const int bar_x=rtl ? (side+sidebar_width-8-bar_w) : (side+8);
        const int stam_x=rtl ? (side+8) : (bar_x+bar_w+6);
        const int bar_y=cy+27;
        fill(renderer,bar_x,bar_y,bar_w,bar_h,SDL_Color{214,220,210,255});
        const int fill_w=std::min<int>(bar_w,std::max<int>(0,static_cast<int>(sd.stamina)*bar_w/999));
        const SDL_Color bar_col=sd.low_guts ? away : (sd.stamina>=500u ? SDL_Color{42,157,92,255} : (sd.stamina>=200u ? gold : away));
        if(fill_w>0)fill(renderer,rtl ? (bar_x+bar_w-fill_w) : bar_x,bar_y,fill_w,bar_h,bar_col);
        outline(renderer,{bar_x,bar_y,bar_w,bar_h},ink);
        const auto stam=std::wstring(classic_ct2_pick(match.language,L"Stam ",L"\u0627\u0644\u0644\u064A\u0627\u0642\u0629 ",L"\u30AC\u30C3\u30C4 "))+ltr_embed(sd.stamina,rtl);
        cache.draw_label(renderer,stam,"Stam "+std::to_string(sd.stamina),stam_x,cy+22,74,20,13,sd.low_guts ? away : ink,true,rtl,false,false);
        if(ccard.active) {
            constexpr int pr_w=94;
            const int mv_w=std::max(80,sidebar_width-16-pr_w-6);
            const int mv_x=rtl ? (side+8+pr_w+6) : (side+8);
            const int pr_x=rtl ? (side+8) : (side+8+mv_w+6);
            const SDL_Color mv_col=ccard.special_affordable ? SDL_Color{20,108,72,255} : SDL_Color{158,52,48,255};
            const SDL_Color pr_bg=ccard.defender_count==0u ? SDL_Color{224,242,232,255}
                : (ccard.defender_count==1u ? SDL_Color{246,238,208,255} : SDL_Color{248,224,222,255});
            const SDL_Color pr_fg=ccard.defender_count==0u ? SDL_Color{22,96,62,255}
                : (ccard.defender_count==1u ? SDL_Color{132,84,14,255} : away);
            cache.draw_label(renderer,ccard.move_badge,
                             mv_x,cy+41,mv_w,15,10,mv_col,true,rtl,false,false);
            fill(renderer,pr_x,cy+41,pr_w,15,pr_bg);
            outline(renderer,{pr_x,cy+41,pr_w,15},pr_fg);
            cache.draw_label(renderer,ccard.pressure_badge,
                             pr_x+3,cy+42,pr_w-6,13,10,pr_fg,true,rtl,true,false);
        }
        if(sd.low_guts && !sd.warning_badge.empty()) {
            const int wy=ccard.active ? (cy+59) : (cy+41);
            fill(renderer,side+6,wy,sidebar_width-12,15,away);
            cache.draw_label(renderer,sd.warning_badge,"LOW GUTS!",side+10,wy,sidebar_width-20,15,11,paper,true,rtl,true,false);
        }
    }
    if(match.playback) {
        const auto& replay=*match.playback;
        cache.draw_label(renderer,chrome.replay_controls,"Space pause | Arrows step | PgUp/Dn events",
                         side,496,sidebar_width,96,15,ink,false,rtl,false,true);
        const auto steps=ltr_embed(state.last_sequence,rtl)+L" / "+ltr_embed(replay.last_sequence(),rtl);
        const auto ascii_steps=std::to_string(state.last_sequence)+" / "+std::to_string(replay.last_sequence());
        cache.draw_label(renderer,steps,ascii_steps,side,610,sidebar_width,28,16,ink,true,rtl,false,false);
        if(const auto outcome=replay.pass_outcome()) {
            const auto plabel=outcome->kind==PassOutcomeKind::intercepted
                ? classic_ct2_pick(match.language,L"Pass intercepted",L"\u062a\u0645 \u0642\u0637\u0639 \u0627\u0644\u062a\u0645\u0631\u064a\u0631\u0629",L"\u30d1\u30b9\u30ab\u30c3\u30c8")
                : classic_ct2_pick(match.language,L"Pass received",L"\u062a\u0645\u0631\u064a\u0631\u0629 \u0646\u0627\u062c\u062d\u0629",L"\u30d1\u30b9\u6210\u529f");
            const auto wmsg=std::wstring(plabel)+L" - "+classic_player_slot_text(outcome->player_number,match.language);
            const std::string amsg=std::string(outcome->kind==PassOutcomeKind::intercepted ? "Pass intercepted - Player " : "Pass received - Player ")+
                                   std::to_string(outcome->player_number);
            const int toast_x=rtl ? (width-26-390) : 26;
            const int bar_x=rtl ? (toast_x+390-3) : toast_x;
            const int text_x=rtl ? (toast_x+8) : (toast_x+12);
            fill(renderer,toast_x,675,390,29,gold);
            fill(renderer,bar_x,675,3,29,outcome->home_team ? home : away);
            cache.draw_label(renderer,wmsg,amsg,text_x,679,370,22,15,ink,true,rtl,false,false);
        }
        return;
    }
    if(!panel_suppresses_open_controls(match) && !modal_suppresses_rail) {
        const auto help=open_play_player(state) ? chrome.open_play_controls : chrome.menu_controls;
        if(rebirth_fx) {
            const int ly=498,lh=(sgeo.widescreen && !recording) ? 140 : 112;
            const SDL_Color lacc{wdec.accent_color.r,wdec.accent_color.g,wdec.accent_color.b,255};
            fill(renderer,side,ly,sidebar_width,lh,SDL_Color{16,38,52,255});
            outline(renderer,{side,ly,sidebar_width,lh},SDL_Color{72,118,144,255});
            const int lew=static_cast<int>(wdec.active_edge_thickness_px);
            const int lex=wdec.active_edge_on_right ? (side+sidebar_width-1-lew) : (side+1);
            fill(renderer,lex,ly+3,lew,lh-6,lacc);
            constexpr int chip_w=92;
            const int chip_x=rtl ? (side+8) : (side+sidebar_width-chip_w-8);
            const int hdr_x=rtl ? (chip_x+chip_w+6) : (side+10);
            const int hdr_w=std::max(80,sidebar_width-chip_w-24);
            cache.draw_label(renderer,wdec.legend_header,
                             hdr_x,ly+4,hdr_w,16,10,lacc,true,rtl,false,false);
            fill(renderer,chip_x,ly+3,chip_w,17,SDL_Color{22,56,74,255});
            outline(renderer,{chip_x,ly+3,chip_w,17},lacc);
            cache.draw_label(renderer,wdec.aspect_chip,
                             chip_x+2,ly+4,chip_w-4,15,9,gold,true,rtl,true,false);
            fill(renderer,side+8,ly+23,sidebar_width-16,1,SDL_Color{56,94,116,255});
            const std::size_t row_cap=(lh>=136) ? 5u : 4u;
            const int row_h=(lh>=136) ? 21 : 20;
            constexpr int kw=76;
            for(std::size_t ri=0u;ri<row_cap;++ri) {
                const auto& r=wdec.legend_rows[ri];
                const int ry=ly+27+static_cast<int>(ri)*row_h;
                const int kx=rtl ? (side+sidebar_width-10-kw) : (side+10);
                const int ax=rtl ? (side+10) : (kx+kw+8);
                const int aw=std::max(80,sidebar_width-20-kw-8);
                fill(renderer,kx,ry+1,kw,row_h-4,r.highlight ? SDL_Color{54,48,22,255} : SDL_Color{24,52,70,255});
                outline(renderer,{kx,ry+1,kw,row_h-4},r.highlight ? gold : SDL_Color{88,154,186,255});
                cache.draw_label(renderer,r.keycap,
                                 kx+2,ry+2,kw-4,row_h-6,8,r.highlight ? gold : SDL_Color{216,242,255,255},
                                 true,false,true,false);
                cache.draw_label(renderer,r.action,
                                 ax,ry+2,aw,row_h-6,10,r.highlight ? gold : paper,r.highlight,rtl,false,false);
            }
        } else {
            cache.draw_label(renderer,help,"Arrows move/choose | X menu | Z confirm | Space pause | F2 lang",
                             side,496,sidebar_width,110,15,ink,false,rtl,false,true);
        }
    } else if(match.flow.stage==ClassicMatchFlowStage::interval && !tactics_active(match)) {
        cache.draw_label(renderer,
                         classic_ct2_pick(match.language,
                                   L"T tactics   P password   F2 language",
                                   L"T \u0627\u0644\u062E\u0637\u0637   P \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631   F2 \u0627\u0644\u0644\u063A\u0629",
                                   L"T \u4F5C\u6226   P \u30D1\u30B9\u30EF\u30FC\u30C9   F2 \u8A00\u8A9E"),
                         "T tactics   P password",
                         side,548,sidebar_width,32,15,ink,false,rtl,false,true);
    }
    if(recording) {
        cache.draw_label(renderer,chrome.checkpoint_hint,"F5 save checkpoint",
                         side,612,sidebar_width,24,15,ink,false,rtl,false,false);
    }
    draw_sdl_result_and_period_cards(renderer,match,state,cache,rtl,pitch);
    draw_sdl_duel_and_tactic_cards(renderer,match,paused,state,cache,rtl,pitch);
    draw_sdl_story_and_intro_cards(renderer,match,state,cache,rtl,pitch);
    const bool kickoff_decor_active=draw_sdl_frontend_and_modals(
        renderer,width,match,paused,message,cache,state,rtl,rebirth_fx,pitch,ct2_viewport_active);
    if(match.perf_hud_visible && match.foundation.is_initialized()) {
        const std::wstring mod_t=match.mod_manager.has_mod() ? match.mod_manager.active_mod_title(match.language) : std::wstring{};
        const auto ph=build_classic_perf_hud_view(
            match.foundation,match.language,true,mod_t,classic_audio_duck_pct(match.host_audio));
        if(ph.active) {
            const bool pk_modal=match.extras.build_penalty_shootout_view(
                state,match.flow,match.language,match.mod_manager.name_overrides(match.language),&match.content).active;
            const bool ht_modal=match.extras.build_halftime_briefing_view(
                state,match.flow,match.language,match.mod_manager.name_overrides(match.language),
                match.extras.preview_period_banner() && match.extras.preview_match_stats()).active;
            const bool res_modal=(match.flow.stage==ClassicMatchFlowStage::finished ||
                                  session.phase==FieldSessionPhase::match_result_pending);
            const bool tactics_modal=tactics_active(match) || match.extras.preview_tactics();
            const bool stats_modal=match.extras.stats_drawer().active() || match.extras.preview_match_stats();
            const bool avoid_bottom_modal=should_nudge_classic_perf_hud_above_pitch(
                pk_modal,ht_modal,res_modal,tactics_modal,stats_modal,
                match.extras.goal_fx().active(),match.debug_overlay);
            const auto r=compute_classic_perf_hud_rect(
                pitch.x,pitch.y,pitch.w,pitch.h,ph.right_to_left,avoid_bottom_modal);
            const SDL_Color bd=ph.is_gl33 ? SDL_Color{110,235,168,255} : SDL_Color{96,178,224,255};
            fill(renderer,r.x,r.y,r.w,r.h,SDL_Color{14,32,46,255});
            outline(renderer,{r.x,r.y,r.w,r.h},bd);
            const int bw=62,cw=96;
            const int bx=ph.right_to_left ? (r.right()-bw-3) : (r.x+3);
            const int cx=ph.right_to_left ? (r.x+3) : (r.right()-cw-3);
            const int mx=ph.right_to_left ? (cx+cw+4) : (bx+bw+4);
            const int mw=std::max(36,r.w-bw-cw-14);
            fill(renderer,bx,r.y+3,bw,r.h-6,ph.is_gl33 ? SDL_Color{20,76,56,255} : SDL_Color{24,54,76,255});
            outline(renderer,{bx,r.y+3,bw,r.h-6},ph.is_gl33 ? bd : gold);
            cache.draw_label(renderer,ph.backend_badge,ph.is_gl33 ? "GL 3.3" : "SW",
                             bx+2,r.y+4,bw-4,r.h-8,9,ph.is_gl33 ? SDL_Color{190,255,212,255} : gold,true,rtl,true,false);
            cache.draw_label(renderer,ph.metrics_line,
                             mx,r.y+(ph.duck_active ? 2 : 4),mw,r.h-(ph.duck_active ? 8 : 8),10,paper,true,rtl,true,false);
            if(ph.duck_active && mw>=32) {
                const int bar_w=mw-4;
                const int fill_w=std::max(2,(bar_w*ph.bgm_duck_pct)/100);
                const int fx=rtl ? (mx+2+bar_w-fill_w) : (mx+2);
                fill(renderer,mx+2,r.y+r.h-6,bar_w,4,SDL_Color{18,40,56,255});
                fill(renderer,fx,r.y+r.h-6,fill_w,4,gold);
                outline(renderer,{mx+2,r.y+r.h-6,bar_w,4},SDL_Color{72,132,168,255});
            }
            fill(renderer,cx,r.y+3,cw,r.h-6,SDL_Color{20,44,62,255});
            outline(renderer,{cx,r.y+3,cw,r.h-6},SDL_Color{96,158,186,255});
            cache.draw_label(renderer,ph.context_badge,
                             cx+2,r.y+4,cw-4,r.h-8,9,SDL_Color{187,228,236,255},true,rtl,true,false);
        }
    }
    if(match.online_runtime && match.online_runtime->active()) {
        const auto oh=match.online_runtime->hud(match.language);
        if(oh.visible && !oh.compact_line.empty()) {
            const int ow=std::min(440,pitch.w-24),oh_h=20;
            const int ox=oh.badge_side==ClassicUiSide::right ? (pitch.x+pitch.w-ow-10) : (pitch.x+10);
            const int oy=pitch.y+pitch.h-oh_h-8;
            const SDL_Color obd=oh.desynced ? SDL_Color{242,102,96,255} : SDL_Color{110,235,168,255};
            fill(renderer,ox,oy,ow,oh_h,SDL_Color{14,32,46,255});
            outline(renderer,{ox,oy,ow,oh_h},obd);
            cache.draw_label(renderer,oh.compact_line,
                             ox+6,oy+2,ow-12,oh_h-4,10,paper,true,oh.right_to_left,true,false);
        }
    }
    const bool live_pause_modal=paused &&
        ((message.empty() &&
          (match.extras.focus_loss_paused() || match.preview_pause_menu || !match.extras.render_check_active())) ||
         (!message.empty() && !match.extras.render_check_active()));
    if(rebirth_fx && !ct2_viewport_active &&
       match.password_ui.mode==ClassicPasswordOverlayMode::hidden &&
       !live_pause_modal && !match.story.active() && !match.extras.frontend_active() &&
       !match.extras.mod_browser().active() && !match.extras.save_browser().active() &&
       !match.extras.keybind_help().active() && !match.extras.stats_drawer().active() &&
       !match.extras.settings_card().active() && !match.extras.campaign_loop().intro_active() &&
       !match.extras.replay_theater().active() && !match.extras.preview_subs() &&
       !match.extras.preview_tactics() && !tactics_active(match) &&
       !match.extras.preview_lineup() && !match.extras.preview_action_menu() &&
       !match.extras.preview_pk_shootout() && !match.extras.preview_story_cutscene() &&
       !match.extras.preview_xp_card() && !match.extras.preview_match_stats() &&
       !match.extras.preview_period_banner() && !match.extras.preview_set_piece() &&
       !(match.flow.stage==ClassicMatchFlowStage::finished ||
         session.phase==FieldSessionPhase::match_result_pending ||
         match.preview_result_xp)) {
        const std::uint8_t carrier_slot=field.ball_owner<22u
            ? field.ball_owner
            : (field.side==0u ? std::uint8_t{10u} : std::uint8_t{20u});
        const auto& cp=field.roster[carrier_slot];
        ClassicLiveHudCarrierInput cin{};
        cin.stage_zero_based=session.experience ? session.experience->opponent_stage : match.flow.original.stage;
        cin.carrier_slot=carrier_slot;
        cin.side=field.side;
        cin.player_type=cp.type;
        cin.stamina=cp.stamina;
        cin.low_guts_preview=match.extras.preview_low_guts();
        cin.carrier_name=cp.type>0u
            ? classic_player_type_name(cp.type,match.language,match.mod_manager.name_overrides(match.language))
            : std::wstring{};
        const auto cv=build_classic_live_hud_carrier_view(match.sprite_renderer,cin,match.language);
        if(cv.active && !kickoff_decor_active) {
            const bool perf_bottom=match.perf_hud_visible && match.foundation.is_initialized() &&
                !should_nudge_classic_perf_hud_above_pitch(
                    false,false,false,false,false,match.extras.goal_fx().active(),match.debug_overlay);
            const auto cr=compute_classic_live_hud_carrier_rect(
                pitch.x,pitch.y,pitch.w,pitch.h,cv.right_to_left,perf_bottom);
            const SDL_Color acc=cv.low_guts ? SDL_Color{242,102,96,255}
                : (cv.home_possession ? gold : SDL_Color{236,112,108,255});
            fill(renderer,cr.x,cr.y,cr.w,cr.h,ink);
            outline(renderer,{cr.x,cr.y,cr.w,cr.h},acc);
            fill(renderer,rtl ? (cr.x+cr.w-3) : cr.x,cr.y,3,cr.h,acc);
            const int sw_x=rtl ? (cr.x+cr.w-16) : (cr.x+7);
            fill(renderer,sw_x,cr.y+5,7,12,
                 SDL_Color{cv.carrier_kit.jersey_primary.r,cv.carrier_kit.jersey_primary.g,cv.carrier_kit.jersey_primary.b,255});
            outline(renderer,{sw_x,cr.y+5,7,12},paper);
            constexpr int role_w=46;
            const int role_x=rtl ? (cr.x+6) : (cr.x+cr.w-6-role_w);
            const int name_x=rtl ? (cr.x+6+role_w+4) : (sw_x+10);
            const int name_w=std::max(60,cr.w-28-role_w);
            fill(renderer,role_x,cr.y+3,role_w,14,cv.home_possession ? SDL_Color{20,74,54,255} : SDL_Color{84,28,36,255});
            outline(renderer,{role_x,cr.y+3,role_w,14},acc);
            cache.draw_label(renderer,cv.role_tag,
                             role_x+2,cr.y+3,role_w-4,13,9,acc,true,rtl,true,false);
            cache.draw_label(renderer,cv.name_line,
                             name_x,cr.y+2,name_w,15,10,paper,true,rtl,false,false);
            const int bar_x=cr.x+7,bar_w=std::max(54,cr.w-84),bar_y=cr.y+22,bar_h=7;
            const int g_x=rtl ? (cr.x+6) : (cr.x+cr.w-74);
            const int b_x=rtl ? (cr.x+78) : bar_x;
            fill(renderer,b_x,bar_y,bar_w,bar_h,SDL_Color{16,38,52,255});
            const int fw=(bar_w*static_cast<int>(cv.stamina_pct))/100;
            if(fw>0) {
                const int fx=rtl ? (b_x+bar_w-fw) : b_x;
                fill(renderer,fx,bar_y,fw,bar_h,cv.low_guts ? SDL_Color{242,102,96,255} : SDL_Color{72,214,148,255});
            }
            outline(renderer,{b_x,bar_y,bar_w,bar_h},acc);
            cache.draw_label(renderer,cv.guts_badge,
                             g_x,cr.y+18,68,15,9,cv.low_guts ? SDL_Color{255,196,192,255} : gold,true,rtl,true,false);
        }
        const auto bm_chk=build_classic_boss_moment_banner_view(
            match.foundation,state,match.language,rebirth_fx,match.mod_manager.name_overrides(match.language));
        const auto halo_chk=build_classic_boss_carrier_halo_view(
            match.foundation,state,match.language,rebirth_fx,match.extras.goal_fx().active(),
            match.mod_manager.name_overrides(match.language));
        const auto et_chk=match.extras.build_event_toast_view(state,match.flow,match.language);
        const StadiumWeatherKind wk=match.foundation.is_initialized()
            ? match.foundation.ecs().weather_state().kind
            : StadiumWeatherKind::clear;
        const bool shd_on=match.mod_manager.has_mod() ||
            match.foundation.active_backend_kind()==RenderBackendKind::opengl_33_core;
        const auto tv=build_classic_live_hud_toast_view(
            wk,bm_chk.active,bm_chk.title_line,shd_on,match.extras.shader_label(match.language),match.language);
        if(tv.active && !match.duel_cutin.active() && !kickoff_decor_active &&
           !match.extras.duel_overlay().build_snapshot(state,match.language).active) {
            const auto tr=compute_classic_live_hud_toast_rect(
                pitch.x,pitch.y,pitch.w,tv.right_to_left,et_chk.active,bm_chk.active,
                halo_chk.active && !halo_chk.ticker_text.empty());
            const SDL_Color tbd=tv.boss_active ? gold : SDL_Color{96,214,255,255};
            fill(renderer,tr.x,tr.y,tr.w,tr.h,SDL_Color{20,24,48,255});
            outline(renderer,{tr.x,tr.y,tr.w,tr.h},tbd);
            fill(renderer,rtl ? (tr.x+tr.w-3) : tr.x,tr.y,3,tr.h,tbd);
            constexpr int tbw=76;
            const int tbx=rtl ? (tr.x+tr.w-6-tbw) : (tr.x+6);
            const int tpx=rtl ? (tr.x+6) : (tbx+tbw+6);
            const int tpw=std::max(60,tr.w-18-tbw);
            fill(renderer,tbx,tr.y+4,tbw,14,SDL_Color{42,32,78,255});
            outline(renderer,{tbx,tr.y+4,tbw,14},tbd);
            cache.draw_label(renderer,tv.badge_pill,
                             tbx+2,tr.y+4,tbw-4,13,9,gold,true,rtl,true,false);
            cache.draw_label(renderer,tv.primary_line,
                             tpx,tr.y+3,tpw,15,10,paper,true,rtl,false,false);
            cache.draw_label(renderer,tv.secondary_line,
                             tr.x+7,tr.y+19,tr.w-14,14,9,SDL_Color{178,228,248,255},false,rtl,false,false);
        }
    }
    const bool sp_modal_busy=
        match.password_ui.mode!=ClassicPasswordOverlayMode::hidden ||
        match.story.active() || match.extras.frontend_active() ||
        match.extras.mod_browser().active() || match.extras.save_browser().active() ||
        match.extras.keybind_help().active() || match.extras.stats_drawer().active() ||
        match.extras.settings_card().active() || match.extras.campaign_loop().intro_active() ||
        match.sp_runtime.achievements_gallery_active();
    const auto sp_tut=match.sp_runtime.build_tutorial_view(match.language);
    if(sp_tut.visible && !sp_modal_busy) {
        const int tw=std::min(520,pitch.w-32),th=56;
        const int tx=pitch.x+(pitch.w-tw)/2,ty=pitch.y+12;
        fill(renderer,tx,ty,tw,th,ink);
        outline(renderer,{tx,ty,tw,th},SDL_Color{96,214,255,255});
        fill(renderer,rtl ? (tx+tw-4) : tx,ty,4,th,gold);
        constexpr int prog_w=118;
        const int px_prog=rtl ? (tx+10) : (tx+tw-10-prog_w);
        const int title_x=rtl ? (px_prog+prog_w+8) : (tx+12);
        const int title_w=std::max(100,tw-24-prog_w-8);
        cache.draw_label(renderer,sp_tut.title,
                         title_x,ty+4,title_w,18,12,gold,true,rtl,false,false);
        fill(renderer,px_prog,ty+4,prog_w,18,SDL_Color{22,56,76,255});
        outline(renderer,{px_prog,ty+4,prog_w,18},SDL_Color{96,214,255,255});
        cache.draw_label(renderer,sp_tut.progress_label,
                         px_prog+3,ty+5,prog_w-6,16,10,SDL_Color{188,236,255,255},true,rtl,true,false);
        cache.draw_label(renderer,sp_tut.objective,
                         tx+12,ty+23,tw-24,15,10,paper,false,rtl,false,false);
        cache.draw_label(renderer,sp_tut.controls_hint,
                         tx+12,ty+39,tw-24,13,9,SDL_Color{176,214,228,255},false,rtl,false,false);
    }
    const auto sp_ach_toast=match.sp_runtime.build_achievement_toast_view(match.language);
    if(sp_ach_toast.visible && !match.sp_runtime.achievements_gallery_active()) {
        const int aw=std::min(440,pitch.w-36),ah=42;
        const int ax=pitch.x+(pitch.w-aw)/2,ay=pitch.y+pitch.h-ah-36;
        fill(renderer,ax,ay,aw,ah,SDL_Color{20,56,44,255});
        outline(renderer,{ax,ay,aw,ah},gold);
        fill(renderer,rtl ? (ax+aw-4) : ax,ay,4,ah,gold);
        cache.draw_label(renderer,sp_ach_toast.title,
                         ax+12,ay+4,aw-24,16,11,gold,true,rtl,true,false);
        cache.draw_label(renderer,sp_ach_toast.description,
                         ax+12,ay+21,aw-24,16,10,SDL_Color{228,255,232,255},false,rtl,true,false);
    }
    const auto sp_gallery=match.sp_runtime.build_achievements_gallery_view(match.language);
    if(sp_gallery.active) {
        const int gx=pitch.x+20,gy=pitch.y+18,gw=pitch.w-40,gh=pitch.h-36;
        fill(renderer,gx,gy,gw,gh,ink);
        outline(renderer,{gx,gy,gw,gh},gold);
        outline(renderer,{gx+3,gy+3,gw-6,gh-6},paper);
        constexpr int sum_w=138;
        const int sx=rtl ? (gx+14) : (gx+gw-14-sum_w);
        const int tx=rtl ? (sx+sum_w+8) : (gx+14);
        const int tw=std::max(100,gw-28-sum_w-8);
        cache.draw_label(renderer,sp_gallery.header_title,
                         tx,gy+10,tw,22,16,gold,true,rtl,false,false);
        fill(renderer,sx,gy+10,sum_w,22,SDL_Color{22,68,52,255});
        outline(renderer,{sx,gy+10,sum_w,22},gold);
        cache.draw_label(renderer,sp_gallery.summary_line,
                         sx+4,gy+12,sum_w-8,18,11,gold,true,rtl,true,false);
        const int row_h=std::max(44,(gh-76)/5);
        for(std::size_t ri=0u;ri<sp_gallery.items.size() && ri<5u;++ri) {
            const auto& row=sp_gallery.items[ri];
            const int ry=gy+40+static_cast<int>(ri)*row_h;
            fill(renderer,gx+14,ry,gw-28,row_h-5,row.unlocked ? SDL_Color{20,58,48,255} : SDL_Color{18,36,50,255});
            outline(renderer,{gx+14,ry,gw-28,row_h-5},row.unlocked ? gold : SDL_Color{68,94,110,255});
            constexpr int st_w=108;
            const int rbx=rtl ? (gx+20) : (gx+gw-20-st_w);
            const int rtx=rtl ? (rbx+st_w+8) : (gx+22);
            const int rtw=std::max(80,gw-48-st_w);
            fill(renderer,rbx,ry+4,st_w,18,row.unlocked ? SDL_Color{24,88,64,255} : SDL_Color{28,48,64,255});
            outline(renderer,{rbx,ry+4,st_w,18},row.unlocked ? SDL_Color{110,235,168,255} : SDL_Color{96,124,140,255});
            cache.draw_label(renderer,row.status_badge,
                             rbx+3,ry+5,st_w-6,16,9,row.unlocked ? SDL_Color{196,255,220,255} : SDL_Color{180,204,212,255},
                             true,rtl,true,false);
            cache.draw_label(renderer,row.title,
                             rtx,ry+4,rtw,18,12,row.unlocked ? gold : paper,true,rtl,false,false);
            cache.draw_label(renderer,row.description,
                             rtx,ry+23,rtw,16,10,SDL_Color{182,216,226,255},false,rtl,false,false);
        }
        cache.draw_label(renderer,sp_gallery.controls_hint,
                         gx+14,gy+gh-24,gw-28,16,10,SDL_Color{187,212,198,255},false,rtl,true,false);
    }
    if(story_fx.flash_active()) {
        SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer,255,252,236,story_fx.flash_alpha);
        const SDL_Rect full{0,0,width,height};
        SDL_RenderFillRect(renderer,&full);
        SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_NONE);
    }
}

void draw_sdl_result_and_period_cards(
    SDL_Renderer* renderer,const Match& match,const MatchRuntimeState& state,
    ClassicSdlRenderCache& cache,bool rtl,const SDL_Rect& pitch) {
    const auto& session=state.session;
    if((match.flow.stage==ClassicMatchFlowStage::finished || session.phase==FieldSessionPhase::match_result_pending || match.preview_result_xp) &&
       match.password_ui.mode==ClassicPasswordOverlayMode::hidden &&
       !match.story.active() && !match.extras.frontend_active() && !match.extras.save_browser().active()) {
        const bool xp_step=(match.extras.post_match_flow_step()==ClassicPostMatchFlowStep::xp_levelup);
        const auto ms_res=match.extras.build_match_stats_summary(state,match.stats,match.flow,match.language);
        const auto hg_opt=(!ms_res.is_preview && session.score) ? std::optional<std::uint8_t>{session.score->left_goals} : std::nullopt;
        const auto ag_opt=(!ms_res.is_preview && session.score) ? std::optional<std::uint8_t>{session.score->right_goals} : std::nullopt;
        const auto glog_res=match.extras.build_goal_log_view(
            match.language,match.mod_manager.name_overrides(match.language),ms_res.is_preview,hg_opt,ag_opt);
        const auto camp=build_classic_post_match_campaign_summary(
            state,match.flow,match.language,match.mod_manager.name_overrides(match.language));
        const auto xp=match.extras.build_xp_progression_card(
            state,match.flow,match.content,match.language,match.mod_manager.name_overrides(match.language),xp_step);
        const auto post_view=match.extras.campaign_loop().build_post_match_view(state,match.flow,match.language);
        const bool has_pwd_or_rib=!post_view.continue_password_line.empty() ||
            (xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty());

        ClassicResultXpDecorInput rdec_in{};
        rdec_in.stage_zero_based=camp.stage_zero_based;
        rdec_in.home_goals=camp.home_goals;
        rdec_in.away_goals=camp.away_goals;
        rdec_in.decided_by_penalties=match.flow.summary && match.flow.summary->decided_by_penalties;
        rdec_in.pk_home=match.flow.summary && match.flow.summary->penalties ? match.flow.summary->penalties->home_scored : 0u;
        rdec_in.pk_away=match.flow.summary && match.flow.summary->penalties ? match.flow.summary->penalties->away_scored : 0u;
        rdec_in.campaign_complete=camp.campaign_complete;
        rdec_in.leveled_up=xp.leveled_up;
        rdec_in.xp_gained=xp.xp_gained>0u ? xp.xp_gained : camp.xp_earned;
        rdec_in.level_before=xp.level_before;
        rdec_in.level_after=xp.level_after;
        rdec_in.progress_pct=xp.progress_pct;
        rdec_in.home_team=ms_res.home_header;
        rdec_in.away_team=ms_res.away_header;
        const auto rdec=build_classic_result_xp_decor_view(match.sprite_renderer,rdec_in,match.language);

        const bool compact=(pitch.h<420);
        const int bx=pitch.x+12,bw=pitch.w-24;
        const int by=compact ? (pitch.y+4) : (pitch.y+12);
        const int card_h=compact ? 88 : 116;
        const int step_h=compact ? 26 : 34;
        const int ms_row_step=compact ? 17 : 25;
        const int ms_h=ms_res.active ? (22+5*ms_row_step) : 0;
        const int req_bh=xp_step
            ? (compact ? 356 : std::max(pitch.h-24,386))
            : (70+(card_h+6)+(step_h+6)+(ms_res.active ? (ms_h+6) : 0)+
               (glog_res.active ? 26 : 0)+(has_pwd_or_rib ? 24 : 0)+34);
        const int bh=compact ? std::max(pitch.h-16,req_bh) : std::max(req_bh,pitch.h-64);

        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},paper);

        if(xp_step) {
            const auto res_out=build_classic_result_outcome_view(
                camp.home_goals,camp.away_goals,camp.campaign_complete,
                match.flow.summary && match.flow.summary->decided_by_penalties,
                match.flow.summary && match.flow.summary->penalties ? match.flow.summary->penalties->home_scored : 0u,
                match.flow.summary && match.flow.summary->penalties ? match.flow.summary->penalties->away_scored : 0u,
                match.language);
            constexpr int hdr_badge_w=126;
            const int r_ob_x=rtl ? (bx+16) : (bx+bw-16-hdr_badge_w);
            const int r_ct_x=rtl ? (bx+bw-16-hdr_badge_w) : (bx+16);
            const int r_ttl_x=bx+16+hdr_badge_w+8;
            const int r_ttl_w=std::max(120,bw-32-(hdr_badge_w+8)*2);
            const SDL_Color ob_bg=rdec.home_win ? SDL_Color{22,82,56,255}
                : (rdec.away_win ? SDL_Color{96,28,34,255} : SDL_Color{28,54,72,255});
            const SDL_Color ob_bd=rdec.campaign_complete ? gold
                : (rdec.home_win ? SDL_Color{96,224,158,255} : (rdec.away_win ? SDL_Color{236,112,104,255} : SDL_Color{128,188,214,255}));
            fill(renderer,r_ob_x,by+8,hdr_badge_w,20,ob_bg);
            outline(renderer,{r_ob_x,by+8,hdr_badge_w,20},ob_bd);
            cache.draw_label(renderer,rdec.outcome_banner,"OUTCOME",r_ob_x+4,by+9,hdr_badge_w-8,18,10,
                             rdec.campaign_complete ? gold : paper,true,rtl,true,false);
            fill(renderer,r_ct_x,by+8,hdr_badge_w,20,SDL_Color{22,48,66,255});
            outline(renderer,{r_ct_x,by+8,hdr_badge_w,20},gold);
            cache.draw_label(renderer,res_out.cta_badge,"NEXT",r_ct_x+4,by+9,hdr_badge_w-8,18,10,gold,true,rtl,true,false);
            cache.draw_label(renderer,xp.header_label,"POST-MATCH XP",r_ttl_x,by+8,r_ttl_w,22,16,gold,true,rtl,true,false);

            fill(renderer,bx+16,by+32,bw-32,26,SDL_Color{18,40,56,255});
            outline(renderer,{bx+16,by+32,bw-32,26},SDL_Color{76,120,144,255});
            draw_sdl_kit_chip(renderer,bx+22,by+37,10,4,16,rdec.display_left_kit,gold);
            draw_sdl_kit_chip(renderer,bx+bw-36,by+37,10,4,16,rdec.display_right_kit,paper);
            cache.draw_label(renderer,camp.header_line,"Campaign Summary",bx+42,by+35,bw-84,20,12,paper,true,rtl,true,false);

            const int half_w=(bw-48)/2;
            const int col1_x=rtl ? (bx+bw-20-half_w) : (bx+20);
            const int col2_x=rtl ? (bx+20) : (bx+bw-20-half_w);
            cache.draw_label(renderer,camp.stage_line,"Stage",col1_x,by+62,half_w,18,12,SDL_Color{187,224,240,255},true,rtl,false,false);
            cache.draw_label(renderer,camp.rival_line,"Rival",col2_x,by+62,half_w,18,12,SDL_Color{187,212,198,255},false,rtl,false,false);

            draw_sdl_xp_card_box(renderer,cache,rtl,xp,bx+16,by+82,bw-32,102);

            fill(renderer,bx+16,by+188,bw-32,38,SDL_Color{20,44,58,255});
            outline(renderer,{bx+16,by+188,bw-32,38},SDL_Color{78,128,148,255});
            cache.draw_label(renderer,rdec.xp_bonus_pill,"XP Bonus",col1_x,by+192,half_w,16,11,SDL_Color{168,242,192,255},true,rtl,false,false);
            cache.draw_label(renderer,camp.level_ups_line,"Level Ups",col2_x,by+192,half_w,16,11,gold,true,rtl,false,false);
            cache.draw_label(renderer,camp.next_stage_line,"Next Stage",bx+20,by+208,bw-40,16,11,paper,true,rtl,true,false);

            const auto stepper=match.extras.build_campaign_cup_stepper(
                camp.stage_zero_based,camp.campaign_complete,match.language);
            const int step_y=by+230,step_bx=bx+16,step_bw=bw-32;
            constexpr int step_gap=6;
            const int node_w=(step_bw-step_gap*4)/5;
            fill(renderer,step_bx,step_y+step_h/2-1,step_bw,2,SDL_Color{72,96,112,255});
            for(std::size_t col=0;col<5u;++col) {
                const auto& st=stepper.steps[col];
                const int nx=step_bx+static_cast<int>(col)*(node_w+step_gap);
                const SDL_Color bg=st.active ? SDL_Color{58,52,24,255} : (st.completed ? SDL_Color{20,66,52,255} : SDL_Color{20,40,54,255});
                const SDL_Color bd=st.active ? gold : (st.completed ? SDL_Color{96,214,152,255} : SDL_Color{72,96,112,255});
                const SDL_Color fg=st.active ? gold : (st.completed ? SDL_Color{178,242,204,255} : SDL_Color{150,174,186,255});
                fill(renderer,nx,step_y,node_w,step_h,bg);
                outline(renderer,{nx,step_y,node_w,step_h},bd);
                cache.draw_label(renderer,st.label,"Cup",nx+4,step_y+4,node_w-8,step_h-8,11,fg,
                                 st.active || st.completed,rtl,true,false);
            }

            const int pwd_y=step_y+step_h+6;
            if(!post_view.continue_password_line.empty() && xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
                constexpr int rib_w=172,gap_r=8;
                const int pwd_x=rtl ? (bx+16+rib_w+gap_r) : (bx+16);
                const int pwd_w=std::max(120,bw-32-rib_w-gap_r);
                const int rib_x=rtl ? (bx+16) : (bx+bw-16-rib_w);
                fill(renderer,pwd_x,pwd_y,pwd_w,20,SDL_Color{22,42,58,255});
                outline(renderer,{pwd_x,pwd_y,pwd_w,20},gold);
                cache.draw_label(renderer,post_view.continue_password_line,
                                 "CMJPWD01: "+post_view.continue_password_ascii,
                                 pwd_x+4,pwd_y+1,pwd_w-8,18,11,gold,true,rtl,true,false);
                fill(renderer,rib_x,pwd_y,rib_w,20,SDL_Color{68,52,16,255});
                outline(renderer,{rib_x,pwd_y,rib_w,20},gold);
                cache.draw_label(renderer,xp.cup_ribbon_badge,"Cup Ribbon",
                                 rib_x+4,pwd_y+1,rib_w-8,18,10,SDL_Color{255,232,138,255},true,rtl,true,false);
            } else if(!post_view.continue_password_line.empty()) {
                fill(renderer,bx+16,pwd_y,bw-32,20,SDL_Color{22,42,58,255});
                outline(renderer,{bx+16,pwd_y,bw-32,20},gold);
                cache.draw_label(renderer,post_view.continue_password_line,
                                 "CMJPWD01: "+post_view.continue_password_ascii,
                                 bx+20,pwd_y+1,bw-40,18,12,gold,true,rtl,true,false);
            } else if(xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
                constexpr int rib_w=220;
                const int rib_x=bx+(bw-rib_w)/2;
                fill(renderer,rib_x,pwd_y,rib_w,20,SDL_Color{68,52,16,255});
                outline(renderer,{rib_x,pwd_y,rib_w,20},gold);
                cache.draw_label(renderer,xp.cup_ribbon_badge,"Cup Ribbon",
                                 rib_x+6,pwd_y+1,rib_w-12,18,11,SDL_Color{255,232,138,255},true,rtl,true,false);
            }
            {
                constexpr int gap=8;
                const int pw=(bw-32-gap*2)/3,fy=by+bh-28;
                std::wstring pill_txt;
                for(std::size_t col=0u;col<3u;++col) {
                    const auto& act=rdec.footer_actions[col];
                    const int px=bx+16+static_cast<int>(col)*(pw+gap);
                    fill(renderer,px,fy,pw,22,act.primary ? SDL_Color{24,78,62,255} : SDL_Color{18,40,56,255});
                    outline(renderer,{px,fy,pw,22},act.primary ? gold : SDL_Color{76,122,148,255});
                    if(act.primary)fill(renderer,rtl ? (px+pw-3) : px,fy,3,22,gold);
                    pill_txt.clear();
                    if(rtl) { pill_txt+=act.label; pill_txt+=L" \u00B7 ["; pill_txt+=act.key_tag; pill_txt+=L"]"; }
                    else { pill_txt+=L"["; pill_txt+=act.key_tag; pill_txt+=L"] "; pill_txt+=act.label; }
                    cache.draw_label(renderer,pill_txt,px+4,fy+2,pw-8,18,11,act.primary ? gold : paper,act.primary,rtl,true,false);
                }
            }
        } else {
        const auto title=camp.campaign_complete
            ? classic_ct2_pick(match.language,L"CAMPAIGN COMPLETE",L"\u0627\u0643\u062A\u0645\u0644\u062A \u0627\u0644\u0628\u0637\u0648\u0644\u0629",L"\u5927\u4F1A\u30AF\u30EA\u30A2\uFF01")
            : classic_ct2_pick(match.language,L"FULL-TIME RESULT SUMMARY",L"\u0645\u0644\u062E\u0635 \u0646\u062A\u064A\u062C\u0629 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629",L"\u8A66\u5408\u7D50\u679C\u30B5\u30DE\u30EA\u30FC");
        const auto res_out=build_classic_result_outcome_view(
            camp.home_goals,camp.away_goals,camp.campaign_complete,
            match.flow.summary && match.flow.summary->decided_by_penalties,
            match.flow.summary && match.flow.summary->penalties ? match.flow.summary->penalties->home_scored : 0u,
            match.flow.summary && match.flow.summary->penalties ? match.flow.summary->penalties->away_scored : 0u,
            match.language);
        constexpr int res_badge_w=128;
        const int r_ob_x=rtl ? (bx+14) : (bx+bw-14-res_badge_w);
        const int r_ct_x=rtl ? (bx+bw-14-res_badge_w) : (bx+14);
        const int r_ttl_x=bx+14+res_badge_w+6;
        const int r_ttl_w=std::max(120,bw-28-(res_badge_w+6)*2);
        cache.draw_label(renderer,title,"Match Result",r_ttl_x,by+7,r_ttl_w,22,16,gold,true,rtl,true,false);
        const SDL_Color ob_bg=rdec.home_win ? SDL_Color{22,82,56,255} : (rdec.away_win ? SDL_Color{96,28,34,255} : SDL_Color{28,54,72,255});
        const SDL_Color ob_bd=rdec.campaign_complete ? gold : (rdec.home_win ? SDL_Color{96,224,158,255} : (rdec.away_win ? SDL_Color{236,112,104,255} : SDL_Color{128,188,214,255}));
        fill(renderer,r_ob_x,by+8,res_badge_w,20,ob_bg);
        outline(renderer,{r_ob_x,by+8,res_badge_w,20},ob_bd);
        cache.draw_label(renderer,rdec.outcome_banner,"OUTCOME",r_ob_x+4,by+9,res_badge_w-8,18,10,
                         rdec.campaign_complete ? gold : paper,true,rtl,true,false);
        fill(renderer,r_ct_x,by+8,res_badge_w,20,SDL_Color{22,48,66,255});
        outline(renderer,{r_ct_x,by+8,res_badge_w,20},gold);
        cache.draw_label(renderer,res_out.cta_badge,"NEXT",r_ct_x+4,by+9,res_badge_w-8,18,10,gold,true,rtl,true,false);

        // Mirrored home/away jersey swatches + final score pill
        const int sb_y=by+32,sb_h=28;
        fill(renderer,bx+16,sb_y,bw-32,sb_h,SDL_Color{16,38,54,255});
        outline(renderer,{bx+16,sb_y,bw-32,sb_h},SDL_Color{76,120,144,255});
        draw_sdl_kit_chip(renderer,bx+22,sb_y+6,10,4,16,rdec.display_left_kit,rtl ? paper : gold);
        draw_sdl_kit_chip(renderer,bx+bw-36,sb_y+6,10,4,16,rdec.display_right_kit,rtl ? gold : paper);
        constexpr int sp_w=164;
        const int sp_x=bx+(bw-sp_w)/2;
        const int tm_w=std::max(80,(bw-32-sp_w-60)/2);
        cache.draw_label(renderer,rdec.display_left_team,"LEFT TEAM",bx+42,sb_y+4,tm_w,20,12,paper,true,rtl,true,false);
        cache.draw_label(renderer,rdec.display_right_team,"RIGHT TEAM",bx+bw-42-tm_w,sb_y+4,tm_w,20,12,paper,true,rtl,true,false);
        fill(renderer,sp_x,sb_y+3,sp_w,22,SDL_Color{26,56,74,255});
        outline(renderer,{sp_x,sb_y+3,sp_w,22},gold);
        cache.draw_label(renderer,rdec.score_pill,
                         "Score "+std::to_string(camp.home_goals)+" : "+std::to_string(camp.away_goals),
                         sp_x+4,sb_y+4,sp_w-8,20,13,gold,true,rtl,true,false);
        {
            const int sbar_w=std::min(280,bw-64),sbar_h=4;
            const int sbar_x=bx+(bw-sbar_w)/2,sbar_y=by+62;
            const int lw=(sbar_w*static_cast<int>(res_out.display_left_score_pct))/100;
            fill(renderer,sbar_x,sbar_y,lw,sbar_h,rtl ? away : home);
            fill(renderer,sbar_x+lw,sbar_y,sbar_w-lw,sbar_h,rtl ? home : away);
            fill(renderer,sbar_x+sbar_w/2-1,sbar_y-1,2,sbar_h+2,gold);
        }

        int cur_y=by+70;
        fill(renderer,bx+16,cur_y,bw-32,card_h,SDL_Color{20,44,58,255});
        outline(renderer,{bx+16,cur_y,bw-32,card_h},gold);
        constexpr int lv_badge_w=188;
        const int hdr_x=rtl ? (bx+24+lv_badge_w+8) : (bx+24);
        const int hdr_w=std::max(120,bw-48-lv_badge_w-8);
        const int lv_x=rtl ? (bx+24) : (bx+bw-24-lv_badge_w);
        cache.draw_label(renderer,camp.header_line,"Campaign Summary",hdr_x,cur_y+4,hdr_w,18,12,gold,true,rtl,false,false);
        fill(renderer,lv_x,cur_y+3,lv_badge_w,18,xp.leveled_up ? SDL_Color{22,82,56,255} : SDL_Color{24,52,70,255});
        outline(renderer,{lv_x,cur_y+3,lv_badge_w,18},xp.leveled_up ? gold : SDL_Color{96,156,176,255});
        cache.draw_label(renderer,rdec.level_progress_badge,"Level Badge",lv_x+4,cur_y+4,lv_badge_w-8,16,10,
                         xp.leveled_up ? SDL_Color{196,255,214,255} : gold,true,rtl,true,false);
        const int half_w=(bw-56)/2;
        const int col1_x=rtl ? (bx+bw-24-half_w) : (bx+24);
        const int col2_x=rtl ? (bx+24) : (bx+bw-24-half_w);
        const int r_gap=compact ? 17 : 22;
        cache.draw_label(renderer,camp.stage_line,"Stage",col1_x,cur_y+23,half_w,16,11,paper,true,rtl,false,false);
        cache.draw_label(renderer,camp.rival_line,"Rival",col2_x,cur_y+23,half_w,16,11,paper,false,rtl,false,false);
        cache.draw_label(renderer,rdec.xp_bonus_pill,"XP Bonus",col1_x,cur_y+23+r_gap,half_w,16,11,SDL_Color{168,232,184,255},true,rtl,false,false);
        cache.draw_label(renderer,camp.level_ups_line,"Level Ups",col2_x,cur_y+23+r_gap,half_w,16,11,gold,false,rtl,false,false);
        const int bar_row_y=cur_y+23+r_gap*2;
        cache.draw_label(renderer,xp.progress_bar_label,"Next Level",col1_x,bar_row_y,half_w,15,10,SDL_Color{190,224,236,255},false,rtl,false,false);
        {
            const int bar_y=bar_row_y+2,bar_h=11;
            fill(renderer,col2_x,bar_y,half_w,bar_h,SDL_Color{14,30,42,255});
            const int fw=(half_w*static_cast<int>(xp.progress_pct))/100;
            if(fw>0) {
                const int fx=rtl ? (col2_x+half_w-fw) : col2_x;
                fill(renderer,fx,bar_y,fw,bar_h,xp.leveled_up ? SDL_Color{72,214,148,255} : SDL_Color{84,192,232,255});
                const int tip_x=rtl ? fx : (fx+fw-std::min(3,fw));
                fill(renderer,tip_x,bar_y,std::min(3,fw),bar_h,gold);
            }
            outline(renderer,{col2_x,bar_y,half_w,bar_h},xp.leveled_up ? gold : SDL_Color{88,168,142,255});
        }
        cache.draw_label(renderer,camp.next_stage_line,"Next Stage",col1_x,bar_row_y+r_gap,half_w,16,11,paper,true,rtl,false,false);
        cache.draw_label(renderer,xp.next_level_hint,"XP Remaining",col2_x,bar_row_y+r_gap,half_w,16,10,SDL_Color{180,226,204,255},false,rtl,false,false);
        cur_y+=card_h+4;

        {
            const auto stepper=match.extras.build_campaign_cup_stepper(
                camp.stage_zero_based,camp.campaign_complete,match.language);
            const int step_bx=bx+16,step_bw=bw-32;
            constexpr int step_gap=6;
            const int node_w=(step_bw-step_gap*4)/5;
            fill(renderer,step_bx,cur_y+step_h/2-1,step_bw,2,SDL_Color{72,96,112,255});
            for(std::size_t col=0;col<5u;++col) {
                const auto& st=stepper.steps[col];
                const int nx=step_bx+static_cast<int>(col)*(node_w+step_gap);
                const SDL_Color bg=st.active ? SDL_Color{58,52,24,255} : (st.completed ? SDL_Color{20,66,52,255} : SDL_Color{20,40,54,255});
                const SDL_Color bd=st.active ? gold : (st.completed ? SDL_Color{96,214,152,255} : SDL_Color{72,96,112,255});
                const SDL_Color fg=st.active ? gold : (st.completed ? SDL_Color{178,242,204,255} : SDL_Color{150,174,186,255});
                fill(renderer,nx,cur_y,node_w,step_h,bg);
                outline(renderer,{nx,cur_y,node_w,step_h},bd);
                if(st.completed) {
                    const int ck_x=rtl ? (nx+6) : (nx+node_w-14);
                    const int ck_y=cur_y+4;
                    SDL_SetRenderDrawColor(renderer,140,242,186,255);
                    SDL_RenderDrawLine(renderer,ck_x,ck_y+4,ck_x+3,ck_y+7);
                    SDL_RenderDrawLine(renderer,ck_x+3,ck_y+7,ck_x+8,ck_y+1);
                }
                cache.draw_label(renderer,st.label,"Cup",nx+4,cur_y+(compact ? 4 : 7),node_w-8,step_h-8,10,fg,
                                 st.active || st.completed,rtl,true,false);
            }
            cur_y+=step_h+4;
        }
        if(ms_res.active) {
            fill(renderer,bx+16,cur_y,bw-32,ms_h,SDL_Color{16,38,52,255});
            outline(renderer,{bx+16,cur_y,bw-32,ms_h},SDL_Color{78,118,136,255});
            const int sx=bx+24,sw=bw-48;
            const int side_w=std::max(80,(sw-150)/2);
            const int mid_w=sw-side_w*2-8;
            const int l_x=sx,m_x=sx+side_w+4,r_x=sx+sw-side_w;
            const SDL_Color lh_c=rtl ? SDL_Color{255,158,146,255} : SDL_Color{132,212,252,255};
            const SDL_Color rh_c=rtl ? SDL_Color{132,212,252,255} : SDL_Color{255,158,146,255};
            cache.draw_label(renderer,ms_res.display_left_header,"LEFT",l_x,cur_y+3,side_w,14,10,lh_c,true,rtl,true,false);
            cache.draw_label(renderer,ms_res.title,"STATS",m_x,cur_y+3,mid_w,14,10,gold,true,rtl,true,false);
            cache.draw_label(renderer,ms_res.display_right_header,"RIGHT",r_x,cur_y+3,side_w,14,10,rh_c,true,rtl,true,false);
            const SDL_Color l_bar=rtl ? away : home;
            const SDL_Color r_bar=rtl ? home : away;
            for(std::size_t ri=0u;ri<5u;++ri) {
                const auto& row=ms_res.rows[ri];
                const int ry=cur_y+20+static_cast<int>(ri)*ms_row_step;
                cache.draw_label(renderer,row.display_left_text,l_x,ry,side_w,14,compact ? 10 : 11,paper,true,rtl,true,false);
                cache.draw_label(renderer,row.label,"Stat",m_x,ry,mid_w,14,compact ? 10 : 11,SDL_Color{196,222,212,255},false,rtl,true,false);
                cache.draw_label(renderer,row.display_right_text,r_x,ry,side_w,14,compact ? 10 : 11,paper,true,rtl,true,false);
                const int bar_y=ry+(compact ? 13 : 18),bar_h=compact ? 3 : 4;
                const int lw=(sw*static_cast<int>(row.display_left_pct))/100;
                fill(renderer,sx,bar_y,lw,bar_h,l_bar);
                fill(renderer,sx+lw,bar_y,sw-lw,bar_h,r_bar);
                fill(renderer,sx+sw/2-1,bar_y-1,2,bar_h+2,gold);
            }
            cur_y+=ms_h+6;
        }
        if(glog_res.active) {
            draw_sdl_goal_log_strip(renderer,cache,glog_res,bx+16,cur_y,bw-32,22);
            cur_y+=24;
        }
        if(!post_view.continue_password_line.empty() && xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
            constexpr int rib_w=172,gap_r=8;
            const int pwd_x=rtl ? (bx+16+rib_w+gap_r) : (bx+16);
            const int pwd_w=std::max(120,bw-32-rib_w-gap_r);
            const int rib_x=rtl ? (bx+16) : (bx+bw-16-rib_w);
            fill(renderer,pwd_x,cur_y,pwd_w,20,SDL_Color{22,42,58,255});
            outline(renderer,{pwd_x,cur_y,pwd_w,20},gold);
            cache.draw_label(renderer,post_view.continue_password_line,
                             "CMJPWD01: "+post_view.continue_password_ascii,
                             pwd_x+4,cur_y+1,pwd_w-8,18,11,gold,true,rtl,true,false);
            fill(renderer,rib_x,cur_y,rib_w,20,SDL_Color{68,52,16,255});
            outline(renderer,{rib_x,cur_y,rib_w,20},gold);
            cache.draw_label(renderer,xp.cup_ribbon_badge,"Cup Ribbon",
                             rib_x+4,cur_y+1,rib_w-8,18,10,SDL_Color{255,232,138,255},true,rtl,true,false);
        } else if(!post_view.continue_password_line.empty()) {
            fill(renderer,bx+16,cur_y,bw-32,20,SDL_Color{22,42,58,255});
            outline(renderer,{bx+16,cur_y,bw-32,20},gold);
            cache.draw_label(renderer,post_view.continue_password_line,
                             "CMJPWD01: "+post_view.continue_password_ascii,
                             bx+20,cur_y+1,bw-40,18,12,gold,true,rtl,true,false);
        } else if(xp.cup_milestone_ribbon && !xp.cup_ribbon_badge.empty()) {
            constexpr int rib_w=220;
            const int rib_x=bx+(bw-rib_w)/2;
            fill(renderer,rib_x,cur_y,rib_w,20,SDL_Color{68,52,16,255});
            outline(renderer,{rib_x,cur_y,rib_w,20},gold);
            cache.draw_label(renderer,xp.cup_ribbon_badge,"Cup Ribbon",
                             rib_x+6,cur_y+1,rib_w-12,18,11,SDL_Color{255,232,138,255},true,rtl,true,false);
        }
        {
            constexpr int gap=8;
            const int pw=(bw-32-gap*2)/3,fy=by+bh-28;
            std::wstring pill_txt;
            for(std::size_t col=0u;col<3u;++col) {
                const auto& act=rdec.footer_actions[col];
                const int px=bx+16+static_cast<int>(col)*(pw+gap);
                fill(renderer,px,fy,pw,22,act.primary ? SDL_Color{24,78,62,255} : SDL_Color{18,40,56,255});
                outline(renderer,{px,fy,pw,22},act.primary ? gold : SDL_Color{76,122,148,255});
                if(act.primary)fill(renderer,rtl ? (px+pw-3) : px,fy,3,22,gold);
                pill_txt.clear();
                if(rtl) { pill_txt+=act.label; pill_txt+=L" \u00B7 ["; pill_txt+=act.key_tag; pill_txt+=L"]"; }
                else { pill_txt+=L"["; pill_txt+=act.key_tag; pill_txt+=L"] "; pill_txt+=act.label; }
                cache.draw_label(renderer,pill_txt,px+4,fy+2,pw-8,18,11,act.primary ? gold : paper,act.primary,rtl,true,false);
            }
        }
        }
        const auto hl_banner=match.sp_runtime.build_highlight_banner_view(match.language);
        if(hl_banner.has_bookmarks) {
            const int hl_x=bx+16,hl_w=bw-32,hl_h=20;
            const int hl_y=std::min(by+bh+4,pitch.y+pitch.h-hl_h-2);
            fill(renderer,hl_x,hl_y,hl_w,hl_h,SDL_Color{22,64,52,255});
            outline(renderer,{hl_x,hl_y,hl_w,hl_h},gold);
            const std::wstring hl_txt=rtl
                ? (hl_banner.detail_text+L" \u00B7 "+hl_banner.badge_text)
                : (hl_banner.badge_text+L" \u00B7 "+hl_banner.detail_text);
            cache.draw_label(renderer,hl_txt,
                             hl_x+8,hl_y+2,hl_w-16,hl_h-4,10,gold,true,rtl,true,false);
        }
    }
    if(match.password_ui.mode==ClassicPasswordOverlayMode::hidden &&
       !match.story.active() && !match.extras.frontend_active() &&
       !match.extras.mod_browser().active() && !match.extras.save_browser().active() &&
       !match.extras.keybind_help().active() && !match.extras.stats_drawer().active() &&
       !match.extras.settings_card().active() && !match.extras.campaign_loop().intro_active() &&
       !(match.flow.stage==ClassicMatchFlowStage::finished || session.phase==FieldSessionPhase::match_result_pending)) {
        const auto pbanner=match.extras.build_period_banner(state,match.flow,match.language);
        const bool preview_ht_briefing=match.extras.preview_period_banner() && match.extras.preview_match_stats();
        const auto ht_view=match.extras.build_halftime_briefing_view(
            state,match.flow,match.language,match.mod_manager.name_overrides(match.language),preview_ht_briefing);
        const auto pk_card_guard=match.extras.build_penalty_shootout_view(
            state,match.flow,match.language,match.mod_manager.name_overrides(match.language),&match.content);
        if(ht_view.active && !pk_card_guard.active) {
            const auto glog_ht=match.extras.build_goal_log_view(
                match.language,match.mod_manager.name_overrides(match.language),preview_ht_briefing);
            const auto pview=make_sdl_pbanner_decor(match,state,session,ClassicPeriodBannerPhaseKind::halftime,preview_ht_briefing);
            const int bx=pitch.x+16,by=pitch.y+10,bw=pitch.w-32,bh=std::min(pitch.h-14,glog_ht.active ? 330 : 318);
            fill(renderer,bx,by,bw,bh,ink);
            outline(renderer,{bx,by,bw,bh},gold);
            outline(renderer,{bx+2,by+2,bw-4,bh-4},SDL_Color{78,128,148,255});
            fill(renderer,pview.active_edge_on_right ? (bx+bw-4) : (bx+1),by+4,3,std::max(8,bh-8),gold);

            constexpr int pill_w=204;
            const int hdr_x=rtl ? (bx+12+pill_w+8) : (bx+12);
            const int hdr_w=std::max(140,bw-24-pill_w-8);
            const int pill_x=rtl ? (bx+12) : (bx+bw-12-pill_w);
            cache.draw_label(renderer,ht_view.title,"HALFTIME",hdr_x,by+8,hdr_w,22,16,gold,true,rtl,false,false);
            fill(renderer,pill_x,by+7,pill_w,20,SDL_Color{20,74,54,255});
            outline(renderer,{pill_x,by+7,pill_w,20},SDL_Color{96,214,152,255});
            cache.draw_label(renderer,ht_view.recovery_pill,"HT Recovery",pill_x+4,by+8,pill_w-8,18,11,
                             SDL_Color{196,255,214,255},true,rtl,true,false);

            const auto ms=match.extras.build_match_stats_summary(
                state,match.stats,match.flow,match.language,preview_ht_briefing || ht_view.active);
            int body_y=by+34;
            if(ms.active) {
                const int ms_h=188;
                fill(renderer,bx+12,body_y,bw-24,ms_h,SDL_Color{18,40,54,255});
                outline(renderer,{bx+12,body_y,bw-24,ms_h},SDL_Color{78,118,136,255});
                draw_sdl_kit_chip(renderer,bx+20,body_y+5,10,6,13,pview.display_left_kit,paper);
                draw_sdl_kit_chip(renderer,bx+bw-36,body_y+5,10,6,13,pview.display_right_kit,paper);
                cache.draw_label(renderer,ms.subtitle,"Score",bx+42,body_y+4,bw-84,18,13,paper,true,rtl,true,false);
                const int sx=bx+18,sw=bw-36;
                const int side_w=std::max(84,(sw-150)/2);
                const int mid_w=sw-side_w*2-8;
                const int l_x=sx,m_x=sx+side_w+4,r_x=sx+sw-side_w;
                const SDL_Color lh_c=rtl ? SDL_Color{255,158,146,255} : SDL_Color{132,212,252,255};
                const SDL_Color rh_c=rtl ? SDL_Color{132,212,252,255} : SDL_Color{255,158,146,255};
                const int hdr_y=body_y+23;
                constexpr int acc_w=88;
                const int hdr_w2=std::max(40,side_w-acc_w-4);
                cache.draw_label(renderer,ms.display_left_header,"LEFT",l_x,hdr_y,hdr_w2,15,11,lh_c,true,rtl,true,false);
                if(!ms.display_left_shot_accuracy_badge.empty()) {
                    const int la_x=l_x+side_w-acc_w;
                    fill(renderer,la_x,hdr_y,acc_w,15,SDL_Color{20,44,60,255});
                    outline(renderer,{la_x,hdr_y,acc_w,15},lh_c);
                    cache.draw_label(renderer,ms.display_left_shot_accuracy_badge,
                                     la_x+2,hdr_y+1,acc_w-4,13,9,lh_c,true,rtl,true,false);
                }
                cache.draw_label(renderer,ms.shot_accuracy_section_label,"Shot Acc",m_x,hdr_y+1,mid_w,14,10,gold,true,rtl,true,false);
                if(!ms.display_right_shot_accuracy_badge.empty()) {
                    fill(renderer,r_x,hdr_y,acc_w,15,SDL_Color{20,44,60,255});
                    outline(renderer,{r_x,hdr_y,acc_w,15},rh_c);
                    cache.draw_label(renderer,ms.display_right_shot_accuracy_badge,
                                     r_x+2,hdr_y+1,acc_w-4,13,9,rh_c,true,rtl,true,false);
                }
                cache.draw_label(renderer,ms.display_right_header,"RIGHT",r_x+acc_w+4,hdr_y,hdr_w2,15,11,rh_c,true,rtl,true,false);
                fill(renderer,sx,hdr_y+17,sw,1,SDL_Color{80,104,116,255});
                const SDL_Color l_bar=rtl ? away : home;
                const SDL_Color r_bar=rtl ? home : away;
                for(std::size_t ri=0u;ri<5u;++ri) {
                    const auto& row=ms.rows[ri];
                    const int ry=hdr_y+21+static_cast<int>(ri)*27;
                    cache.draw_label(renderer,row.display_left_text,l_x,ry,side_w,15,11,paper,true,rtl,true,false);
                    cache.draw_label(renderer,row.label,"Stat",m_x,ry,mid_w,15,10,SDL_Color{196,222,212,255},false,rtl,true,false);
                    cache.draw_label(renderer,row.display_right_text,r_x,ry,side_w,15,11,paper,true,rtl,true,false);
                    const int bar_y=ry+16,bar_h=4;
                    const int lw=(sw*static_cast<int>(row.display_left_pct))/100;
                    fill(renderer,sx,bar_y,lw,bar_h,l_bar);
                    fill(renderer,sx+lw,bar_y,sw-lw,bar_h,r_bar);
                    fill(renderer,sx+sw/2-1,bar_y-1,2,bar_h+2,gold);
                }
                body_y+=ms_h+6;
            }
            if(glog_ht.active) {
                draw_sdl_goal_log_strip(renderer,cache,glog_ht,bx+12,body_y,bw-24,24);
                body_y+=28;
            }
            const SDL_Color abg=ht_view.has_fatigue_alert ? SDL_Color{74,26,30,255} : SDL_Color{18,62,48,255};
            const SDL_Color abd=ht_view.has_fatigue_alert ? SDL_Color{236,98,98,255} : SDL_Color{96,214,152,255};
            const SDL_Color afg=ht_view.has_fatigue_alert ? SDL_Color{255,212,212,255} : SDL_Color{196,255,216,255};
            fill(renderer,bx+12,body_y,bw-24,22,abg);
            outline(renderer,{bx+12,body_y,bw-24,22},abd);
            cache.draw_label(renderer,ht_view.fatigue_alert_line,"HT Fatigue Alert",bx+16,body_y+3,bw-32,16,11,
                             afg,true,rtl,true,false);
            if(pview.show_extras) {
                constexpr int fgap=6;
                const int fx=bx+12,fy=by+bh-27,fw=bw-24,fh=20,pw=(fw-fgap*2)/3;
                for(std::size_t col=0u;col<3u;++col) {
                    const auto& fp=pview.footer_pills[col];
                    const int px_f=fx+static_cast<int>(col)*(pw+fgap);
                    fill(renderer,px_f,fy,pw,fh,fp.primary ? SDL_Color{24,78,62,255} : SDL_Color{18,40,56,255});
                    outline(renderer,{px_f,fy,pw,fh},fp.primary ? gold : SDL_Color{76,122,148,255});
                    if(fp.primary)fill(renderer,rtl ? (px_f+pw-3) : px_f,fy,3,fh,gold);
                    cache.draw_label(renderer,fp.full_text,px_f+3,fy+2,pw-6,fh-4,9,fp.primary ? gold : paper,fp.primary,rtl,true,false);
                }
            } else {
                cache.draw_label(renderer,ht_view.coach_hint,"T: Subs | Z/Enter: 2nd Half",
                                 bx+12,by+bh-26,bw-24,18,12,gold,true,rtl,true,false);
            }
        } else if(pbanner.active && !pk_card_guard.active) {
            const auto wkind=pbanner.is_shootout ? ClassicWhistleBannerKind::shootout
                : (pbanner.is_full_time ? ClassicWhistleBannerKind::full_time
                   : (pbanner.is_extra_time ? ClassicWhistleBannerKind::extra_time : ClassicWhistleBannerKind::halftime));
            const auto pkind=pbanner.is_shootout ? ClassicPeriodBannerPhaseKind::pk_shootout
                : (pbanner.is_full_time ? ClassicPeriodBannerPhaseKind::full_time
                   : (pbanner.is_extra_time
                      ? (classic_period_number(state,match.flow)>=4u ? ClassicPeriodBannerPhaseKind::extra_time_2 : ClassicPeriodBannerPhaseKind::extra_time_1)
                      : ClassicPeriodBannerPhaseKind::halftime));
            const auto pview=make_sdl_pbanner_decor(match,state,session,pkind,match.extras.preview_period_banner());
            const auto wlay=compute_classic_whistle_banner_layout(pitch.x,pitch.y,pitch.w,rtl);
            const SDL_Color acc_col{pview.accent_color.r,pview.accent_color.g,pview.accent_color.b,255};
            const SDL_Color pill_bg=(wkind==ClassicWhistleBannerKind::full_time || wkind==ClassicWhistleBannerKind::shootout)
                ? SDL_Color{108,28,36,255}
                : (wkind==ClassicWhistleBannerKind::extra_time ? SDL_Color{78,56,18,255} : SDL_Color{20,74,54,255});
            fill(renderer,wlay.card.x,wlay.card.y,wlay.card.w,wlay.card.h,ink);
            outline(renderer,{wlay.card.x,wlay.card.y,wlay.card.w,wlay.card.h},gold);
            outline(renderer,{wlay.card.x+3,wlay.card.y+3,wlay.card.w-6,wlay.card.h-6},paper);
            fill(renderer,wlay.accent_stripe.x,wlay.accent_stripe.y,wlay.accent_stripe.w,wlay.accent_stripe.h,acc_col);
            fill(renderer,pview.active_edge_on_right ? (wlay.card.right()-4) : (wlay.card.x+1),
                 wlay.card.y+4,3,std::max(8,wlay.card.h-8),gold);
            cache.draw_label(renderer,pbanner.period_title,"PERIOD",
                             wlay.title_rect.x,wlay.title_rect.y,wlay.title_rect.w,wlay.title_rect.h,16,gold,true,rtl,false,false);
            fill(renderer,wlay.whistle_pill.x,wlay.whistle_pill.y,wlay.whistle_pill.w,wlay.whistle_pill.h,pill_bg);
            outline(renderer,{wlay.whistle_pill.x,wlay.whistle_pill.y,wlay.whistle_pill.w,wlay.whistle_pill.h},acc_col);
            cache.draw_label(renderer,pview.period_badge,
                             wlay.whistle_pill.x+4,wlay.whistle_pill.y+2,wlay.whistle_pill.w-8,wlay.whistle_pill.h-4,10,paper,true,rtl,true,false);
            draw_sdl_kit_chip(renderer,wlay.score_plaque.x-24,wlay.score_plaque.y+7,10,6,13,pview.display_left_kit,paper);
            draw_sdl_kit_chip(renderer,wlay.score_plaque.right()+8,wlay.score_plaque.y+7,10,6,13,pview.display_right_kit,paper);
            fill(renderer,wlay.score_plaque.x,wlay.score_plaque.y,wlay.score_plaque.w,wlay.score_plaque.h,SDL_Color{18,44,60,255});
            outline(renderer,{wlay.score_plaque.x,wlay.score_plaque.y,wlay.score_plaque.w,wlay.score_plaque.h},acc_col);
            cache.draw_label(renderer,pview.score_banner_text,"Score",
                             wlay.score_plaque.x+4,wlay.score_plaque.y+3,wlay.score_plaque.w-8,wlay.score_plaque.h-6,17,paper,true,rtl,true,false);

            const std::uint8_t wh_hg=session.score ? session.score->left_goals : match.flow.home_goals;
            const std::uint8_t wh_ag=session.score ? session.score->right_goals : match.flow.away_goals;
            const auto wstrip=build_classic_whistle_stats_strip(
                state,wh_hg,wh_ag,
                match.stats.teams[0].shots,match.stats.teams[1].shots,
                match.stats.teams[0].passes_completed,match.stats.teams[1].passes_completed,
                match.language);
            {
                const int lw=(wlay.stamina_bar_rect.w*static_cast<int>(wstrip.display_left_stamina_pct))/100;
                fill(renderer,wlay.stamina_bar_rect.x,wlay.stamina_bar_rect.y,lw,wlay.stamina_bar_rect.h,rtl ? away : home);
                fill(renderer,wlay.stamina_bar_rect.x+lw,wlay.stamina_bar_rect.y,wlay.stamina_bar_rect.w-lw,wlay.stamina_bar_rect.h,rtl ? home : away);
                fill(renderer,wlay.stamina_bar_rect.x+wlay.stamina_bar_rect.w/2-1,wlay.stamina_bar_rect.y-1,2,wlay.stamina_bar_rect.h+2,gold);
            }
            cache.draw_label(renderer,pbanner.detail_line,"Period Detail",
                             wlay.detail_rect.x,wlay.detail_rect.y,wlay.detail_rect.w,wlay.detail_rect.h,12,SDL_Color{187,212,198,255},false,rtl,true,false);
            {
                constexpr int gap_p=6;
                const int pw_s=(wlay.stats_strip_rect.w-gap_p*2)/3;
                const std::wstring_view pills[3]{wstrip.shots_pill,wstrip.passes_pill,wstrip.stamina_pill};
                for(std::size_t pi=0u;pi<3u;++pi) {
                    const std::size_t draw_idx=rtl ? (2u-pi) : pi;
                    const int px_p=wlay.stats_strip_rect.x+static_cast<int>(pi)*(pw_s+gap_p);
                    fill(renderer,px_p,wlay.stats_strip_rect.y,pw_s,wlay.stats_strip_rect.h,SDL_Color{18,44,60,255});
                    outline(renderer,{px_p,wlay.stats_strip_rect.y,pw_s,wlay.stats_strip_rect.h},SDL_Color{82,136,162,255});
                    cache.draw_label(renderer,pills[draw_idx],"Stat",px_p+4,wlay.stats_strip_rect.y+5,pw_s-8,wlay.stats_strip_rect.h-10,11,
                                     draw_idx==2u ? SDL_Color{188,242,214,255} : paper,true,rtl,true,false);
                }
            }
            cache.draw_label(renderer,pbanner.continue_hint,"Continue",
                             wlay.hint_rect.x,wlay.hint_rect.y,wlay.hint_rect.w,wlay.hint_rect.h,12,gold,true,rtl,true,false);

            if(pview.show_extras) {
                const int sp_y=wlay.card.bottom()+2;
                const int sp_h=std::max(112,pitch.y+pitch.h-6-sp_y);
                fill(renderer,wlay.card.x,sp_y,wlay.card.w,sp_h,ink);
                outline(renderer,{wlay.card.x,sp_y,wlay.card.w,sp_h},gold);
                fill(renderer,pview.active_edge_on_right ? (wlay.card.right()-4) : (wlay.card.x+1),
                     sp_y+3,3,std::max(8,sp_h-6),gold);

                const int sx=wlay.card.x+14,sw=wlay.card.w-28;
                constexpr int val_w=46;
                const int mid_x=sx+val_w+6,mid_w=std::max(100,sw-val_w*2-12);
                const SDL_Color l_col=rtl ? away : home;
                const SDL_Color r_col=rtl ? home : away;
                const int row_step=std::min(44,std::max(17,(sp_h-36)/5));
                for(std::size_t ri=0u;ri<5u;++ri) {
                    const auto& sr=pview.stat_rows[ri];
                    const int ry=sp_y+8+static_cast<int>(ri)*row_step;
                    cache.draw_label(renderer,sr.display_left_value,
                                     sx,ry,val_w,14,10,paper,true,false,true,false);
                    cache.draw_label(renderer,sr.label,
                                     mid_x,ry,mid_w,13,9,SDL_Color{196,222,212,255},false,rtl,true,false);
                    cache.draw_label(renderer,sr.display_right_value,
                                     sx+sw-val_w,ry,val_w,14,10,paper,true,false,true,false);
                    const int by_bar=ry+13,bh_bar=4;
                    const int lw=(sw*static_cast<int>(sr.display_left_pct))/100;
                    fill(renderer,sx,by_bar,lw,bh_bar,l_col);
                    fill(renderer,sx+lw,by_bar,sw-lw,bh_bar,r_col);
                    fill(renderer,sx+sw/2-1,by_bar-1,2,bh_bar+2,gold);
                }
                {
                    constexpr int fgap=6;
                    const int fx=sx,fy=sp_y+sp_h-24,fw=sw,fh=19,pw=(fw-fgap*2)/3;
                    for(std::size_t col=0u;col<3u;++col) {
                        const auto& fp=pview.footer_pills[col];
                        const int px_f=fx+static_cast<int>(col)*(pw+fgap);
                        fill(renderer,px_f,fy,pw,fh,fp.primary ? SDL_Color{24,78,62,255} : SDL_Color{18,40,56,255});
                        outline(renderer,{px_f,fy,pw,fh},fp.primary ? gold : SDL_Color{76,122,148,255});
                        if(fp.primary)fill(renderer,rtl ? (px_f+pw-3) : px_f,fy,3,fh,gold);
                        cache.draw_label(renderer,fp.full_text,px_f+3,fy+2,pw-6,fh-4,9,fp.primary ? gold : paper,fp.primary,rtl,true,false);
                    }
                }
            }
        }
    }
}

void draw_sdl_duel_and_tactic_cards(
    SDL_Renderer* renderer,const Match& match,bool paused,const MatchRuntimeState& state,
    ClassicSdlRenderCache& cache,bool rtl,const SDL_Rect& pitch) {
    const auto& session=state.session;
    const auto& field=session.current.field;
    const auto cutin_fx=match.duel_cutin.current_screen_fx();
    if(match.password_ui.mode==ClassicPasswordOverlayMode::hidden &&
       !match.story.active() && !match.extras.frontend_active() &&
       !match.extras.mod_browser().active() && !match.extras.save_browser().active() &&
       !match.extras.keybind_help().active() && !match.extras.stats_drawer().active() &&
       !match.extras.settings_card().active() && !match.extras.campaign_loop().intro_active() &&
       !(match.flow.stage==ClassicMatchFlowStage::finished || session.phase==FieldSessionPhase::match_result_pending)) {
        const auto cutin=match.duel_cutin.build_view(
            match.language,match.mod_manager.name_overrides(match.language));
        const auto duel=match.extras.duel_overlay().build_snapshot(
            state,match.language,match.mod_manager.name_overrides(match.language));
        if(cutin.active && cutin_fx.flash_active()) {
            SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer,255,252,236,cutin_fx.flash_alpha);
            SDL_RenderFillRect(renderer,&pitch);
            SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_NONE);
        }
        const bool clash_rebirth_fx=match.extras.difficulty().id!=agy::DifficultyProfileId::original;
        if(cutin.active) {
            const bool has_spec=cutin.is_special_move && !cutin.special_move_badge.empty();
            const bool has_tact=!cutin.tactical_badge.empty();
            const auto lay=compute_classic_duel_cutin_layout(
                pitch.x,pitch.y,pitch.w,pitch.h,rtl,has_spec,has_tact);
            ClassicDuelClashOutcomeInput clash_in{};
            clash_in.active=clash_rebirth_fx;
            clash_in.is_keeper_duel=cutin.is_keeper_beat || cutin.is_keeper_dive_freeze;
            clash_in.is_special_move=cutin.is_special_move;
            clash_in.goal_celebration=(cutin.beat_kind==ClassicDuelCutInBeatKind::goal_celebration || cutin.is_goal_flash);
            clash_in.is_keeper_outlet=(cutin.beat_kind==ClassicDuelCutInBeatKind::keeper_outlet);
            clash_in.is_stunned_keeper=(cutin.beat_kind==ClassicDuelCutInBeatKind::stunned_keeper);
            clash_in.attacker_on_display_left=cutin.attacker_on_display_left;
            clash_in.left_is_home=cutin.display_left.is_home;
            clash_in.attacker_power=cutin.attacker_on_display_left ? cutin.display_left.power : cutin.display_right.power;
            clash_in.defender_power=cutin.attacker_on_display_left ? cutin.display_right.power : cutin.display_left.power;
            clash_in.left_power_pct=cutin.left_power_pct;
            clash_in.stage_zero_based=match.extras.selected_campaign_stage();
            clash_in.beat_kind=cutin.beat_kind;
            clash_in.sprite_pack=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
            clash_in.language=match.language;
            const auto clash_view=build_classic_duel_clash_outcome_view(clash_in);
            const int bx=lay.card.x,by=lay.card.y,bw=lay.card.w,bh=lay.card.h;
            SDL_Color bcol=gold;
            SDL_Color in_col{76,120,140,255};
            SDL_Color badge_bg{28,62,82,255};
            if(cutin.beat_kind==ClassicDuelCutInBeatKind::goal_celebration) {
                bcol=(cutin.streak_phase%2u==0u) ? gold : SDL_Color{255,244,188,255};
                in_col=SDL_Color{196,58,48,255};
                badge_bg=SDL_Color{128,38,32,255};
            } else if(cutin.beat_kind==ClassicDuelCutInBeatKind::stunned_keeper) {
                bcol=(cutin.streak_phase%2u==0u) ? SDL_Color{255,220,118,255} : SDL_Color{242,96,92,255};
                in_col=SDL_Color{168,54,54,255};
                badge_bg=SDL_Color{116,32,38,255};
            } else if(cutin.beat_kind==ClassicDuelCutInBeatKind::ball_flight_streak ||
                      cutin.beat_kind==ClassicDuelCutInBeatKind::shot_approach) {
                bcol=SDL_Color{112,226,246,255};
                in_col=cutin.has_flame_trail ? SDL_Color{176,74,34,255} : SDL_Color{46,126,158,255};
                badge_bg=cutin.has_flame_trail ? SDL_Color{114,42,24,255} : SDL_Color{18,68,94,255};
            } else if(cutin.beat_kind==ClassicDuelCutInBeatKind::keeper_duel ||
                      cutin.beat_kind==ClassicDuelCutInBeatKind::keeper_outlet) {
                bcol=SDL_Color{110,235,168,255};
                in_col=SDL_Color{42,126,96,255};
                badge_bg=SDL_Color{20,76,58,255};
            } else if(cutin.is_special_move) {
                bcol=gold;
                in_col=away;
                badge_bg=SDL_Color{118,38,34,255};
            }
            fill(renderer,bx,by,bw,bh,ink);
            const SDL_Color streak_col=cutin.has_flame_trail
                ? SDL_Color{132,58,28,255}
                : (cutin.is_special_move ? SDL_Color{92,42,46,255} : SDL_Color{30,58,78,255});
            for(int i=0;i<6;++i) {
                const int sy=by+22+i*22;
                if(sy+3>=by+bh-6)break;
                const int sw=110+(i%3)*48;
                const int phase_px=static_cast<int>((cutin.streak_phase*30u+static_cast<unsigned>(i)*42u)%static_cast<unsigned>(std::max(80,bw-sw-16)));
                const int sx=rtl ? (bx+bw-8-sw-phase_px) : (bx+8+phase_px);
                fill(renderer,sx,sy,sw,2,streak_col);
                if(cutin.has_flame_trail && (i%2==0)) {
                    fill(renderer,rtl ? (sx+sw-34) : sx,sy+2,34,1,SDL_Color{244,148,54,255});
                }
            }
            // Keep central text rows crisp over background speed/flame streaks while keeping portrait wings vivid.
            fill(renderer,lay.headline.x-4,lay.headline.y-1,lay.headline.w+8,lay.left_actor_stats.bottom()-lay.headline.y+2,ink);
            fill(renderer,lay.power_line.x-4,lay.power_line.y,lay.power_line.w+8,lay.power_line.h,ink);
            if(cutin.has_net_ripple) {
                const int net_w=36;
                const int net_x=rtl ? (bx+6) : (bx+bw-6-net_w);
                const int amp=cutin.choreo_clips.active
                    ? static_cast<int>(cutin.choreo_clips.net_ripple_norm*5.0f)
                    : 0;
                for(int r=0;r<5;++r) {
                    const int ry=by+32+r*20;
                    const int wave=((static_cast<int>(cutin.net_ripple_phase)+r)%4)*3+amp;
                    const int arc_x=rtl ? (net_x+wave) : (net_x+net_w-20-wave);
                    fill(renderer,arc_x,ry,20,2,SDL_Color{196,238,230,255});
                    fill(renderer,arc_x+4,ry+6,14,1,SDL_Color{122,196,188,255});
                }
            }
            if(cutin.choreo_clips.active && cutin.choreo_clips.post_clang_active) {
                const int clang_px=bx+(rtl ? 10 : (bw-14))+static_cast<int>(cutin.choreo_clips.post_clang_disp_x);
                fill(renderer,clang_px,by+24,4,std::max(12,bh-48),SDL_Color{255,214,102,255});
            }
            outline(renderer,{bx,by,bw,bh},bcol);
            outline(renderer,{bx+3,by+3,bw-6,bh-6},cutin.hitstop_active ? SDL_Color{255,252,232,255} : in_col);
            if(clash_view.active) {
                const SDL_Color acc_col{clash_view.accent_color.r,clash_view.accent_color.g,clash_view.accent_color.b,255};
                const int ew=static_cast<int>(clash_view.active_edge_thickness_px);
                const int ex=clash_view.active_edge_on_right ? (bx+bw-1-ew) : (bx+1);
                fill(renderer,ex,by+4,ew,std::max(8,bh-8),acc_col);
            }

            fill(renderer,lay.beat_badge.x,lay.beat_badge.y,lay.beat_badge.w,lay.beat_badge.h,badge_bg);
            outline(renderer,{lay.beat_badge.x,lay.beat_badge.y,lay.beat_badge.w,lay.beat_badge.h},bcol);
            cache.draw_label(renderer,cutin.beat_badge,"Cut-in",
                             lay.beat_badge.x+3,lay.beat_badge.y+2,lay.beat_badge.w-6,lay.beat_badge.h-4,
                             10,gold,true,rtl,true,false);

            fill(renderer,lay.script_tag.x,lay.script_tag.y,lay.script_tag.w,lay.script_tag.h,SDL_Color{20,44,62,255});
            outline(renderer,{lay.script_tag.x,lay.script_tag.y,lay.script_tag.w,lay.script_tag.h},SDL_Color{96,158,186,255});
            cache.draw_label(renderer,cutin.script_tag,"Script",
                             lay.script_tag.x+3,lay.script_tag.y+2,lay.script_tag.w-6,lay.script_tag.h-4,
                             10,paper,true,rtl,true,false);

            if(has_tact && lay.tactical_badge.valid()) {
                const SDL_Color tact_bg=cutin.is_aerial_duel ? SDL_Color{22,72,96,255} : SDL_Color{24,78,56,255};
                const SDL_Color tact_bd=cutin.is_aerial_duel ? SDL_Color{112,226,246,255} : SDL_Color{110,235,168,255};
                fill(renderer,lay.tactical_badge.x,lay.tactical_badge.y,lay.tactical_badge.w,lay.tactical_badge.h,tact_bg);
                outline(renderer,{lay.tactical_badge.x,lay.tactical_badge.y,lay.tactical_badge.w,lay.tactical_badge.h},tact_bd);
                cache.draw_label(renderer,cutin.tactical_badge,
                                 lay.tactical_badge.x+3,lay.tactical_badge.y+2,lay.tactical_badge.w-6,lay.tactical_badge.h-4,
                                 10,paper,true,rtl,true,false);
            }

            if(has_spec && lay.special_badge.valid()) {
                fill(renderer,lay.special_badge.x,lay.special_badge.y,lay.special_badge.w,lay.special_badge.h,SDL_Color{118,38,34,255});
                outline(renderer,{lay.special_badge.x,lay.special_badge.y,lay.special_badge.w,lay.special_badge.h},gold);
                const int sp_bar_x=rtl ? (lay.special_badge.right()-4) : (lay.special_badge.x+2);
                fill(renderer,sp_bar_x,lay.special_badge.y+2,2,std::max(4,lay.special_badge.h-4),SDL_Color{255,214,102,255});
                cache.draw_label(renderer,cutin.special_move_badge,"Special",
                                 lay.special_badge.x+6,lay.special_badge.y+2,std::max(12,lay.special_badge.w-12),lay.special_badge.h-4,
                                 10,gold,true,rtl,true,false);
            }

            fill(renderer,lay.speed_badge.x,lay.speed_badge.y,lay.speed_badge.w,lay.speed_badge.h,SDL_Color{24,58,76,255});
            outline(renderer,{lay.speed_badge.x,lay.speed_badge.y,lay.speed_badge.w,lay.speed_badge.h},gold);
            cache.draw_label(renderer,cutin.speed_badge,"1x",
                             lay.speed_badge.x+3,lay.speed_badge.y+2,lay.speed_badge.w-6,lay.speed_badge.h-4,
                             10,gold,true,rtl,true,false);

            const auto ribbon=build_classic_duel_cutin_telemetry_ribbon_view(cutin,match.language);
            if(ribbon.keeper_goalpost_frame) {
                const auto& kr=ribbon.keeper_on_left ? lay.left_portrait : lay.right_portrait;
                const int post_x=ribbon.keeper_on_left ? (bx+5) : (bx+bw-8);
                const int post_y=std::max(by+24,kr.y-4);
                const int post_h=std::min(bh-36,kr.h+6);
                const int bar_w=12;
                const int bar_x=ribbon.keeper_on_left ? post_x : (post_x+3-bar_w);
                fill(renderer,post_x,post_y,3,post_h,SDL_Color{238,246,250,255});
                fill(renderer,bar_x,post_y,bar_w,3,SDL_Color{238,246,250,255});
                for(int r=0;r<5;++r) {
                    const int ny=kr.y+4+r*14;
                    if(ny>=kr.bottom())break;
                    const int nx=ribbon.keeper_on_left ? (post_x+3) : (post_x-2);
                    fill(renderer,nx,ny,2,1,SDL_Color{142,206,200,255});
                }
            }

            fill(renderer,lay.left_portrait.x-1,lay.left_portrait.y-1,lay.left_portrait.w+2,lay.left_portrait.h+2,ink);
            fill(renderer,lay.right_portrait.x-1,lay.right_portrait.y-1,lay.right_portrait.w+2,lay.right_portrait.h+2,ink);
            const auto* spr=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
            const auto surf_l=match.story.render_portrait_surface(cutin.display_left.portrait,ClassicPixelFormat::bgra8888,2,spr);
            const auto surf_r=match.story.render_portrait_surface(cutin.display_right.portrait,ClassicPixelFormat::bgra8888,2,spr);
            cache.draw_portrait_surface(renderer,4u,surf_l,lay.left_portrait.x,lay.left_portrait.y,lay.left_portrait.w);
            cache.draw_portrait_surface(renderer,5u,surf_r,lay.right_portrait.x,lay.right_portrait.y,lay.right_portrait.w);

            if(cutin.is_keeper_dive_freeze) {
                const auto& kr=(!cutin.display_right.is_attacker) ? lay.right_portrait : lay.left_portrait;
                outline(renderer,{kr.x-2,kr.y-2,kr.w+4,kr.h+4},SDL_Color{110,235,168,255});
                fill(renderer,kr.x-4,kr.y+8,2,kr.h-16,gold);
                fill(renderer,kr.right()+2,kr.y+8,2,kr.h-16,gold);
            }
            if(!cutin.display_left.role_badge.empty()) {
                fill(renderer,lay.left_portrait.x,lay.left_portrait.bottom()+3,lay.left_portrait.w,14,SDL_Color{20,46,64,255});
                outline(renderer,{lay.left_portrait.x,lay.left_portrait.bottom()+3,lay.left_portrait.w,14},SDL_Color{92,152,180,255});
                cache.draw_label(renderer,cutin.display_left.role_badge,
                                 lay.left_portrait.x+2,lay.left_portrait.bottom()+4,lay.left_portrait.w-4,12,9,paper,true,rtl,true,false);
            }
            if(!cutin.display_right.role_badge.empty()) {
                fill(renderer,lay.right_portrait.x,lay.right_portrait.bottom()+3,lay.right_portrait.w,14,SDL_Color{20,46,64,255});
                outline(renderer,{lay.right_portrait.x,lay.right_portrait.bottom()+3,lay.right_portrait.w,14},SDL_Color{92,152,180,255});
                cache.draw_label(renderer,cutin.display_right.role_badge,
                                 lay.right_portrait.x+2,lay.right_portrait.bottom()+4,lay.right_portrait.w-4,12,9,paper,true,rtl,true,false);
            }

            cache.draw_label(renderer,cutin.headline,"Cut-in Action",
                             lay.headline.x,lay.headline.y,lay.headline.w,lay.headline.h,12,gold,true,rtl,true,false);

            const SDL_Color l_col=cutin.display_left.is_home ? SDL_Color{132,212,252,255} : SDL_Color{255,164,152,255};
            const SDL_Color r_col=cutin.display_right.is_home ? SDL_Color{132,212,252,255} : SDL_Color{255,164,152,255};
            if(clash_view.active && lay.left_actor_name.w>=68 && lay.right_actor_name.w>=68) {
                draw_sdl_kit_chip(renderer,lay.left_actor_name.x,lay.left_actor_name.y+2,8,4,10,clash_view.display_left_kit,SDL_Color{214,226,236,255});
                draw_sdl_kit_chip(renderer,lay.right_actor_name.right()-12,lay.right_actor_name.y+2,8,4,10,clash_view.display_right_kit,SDL_Color{214,226,236,255});
                const int chev_cx=lay.left_actor_name.right()+(lay.right_actor_name.x-lay.left_actor_name.right())/2;
                const int chev_x=chev_cx-9;
                const int chev_y=lay.left_actor_name.y+1;
                const SDL_Color acc_col{clash_view.accent_color.r,clash_view.accent_color.g,clash_view.accent_color.b,255};
                fill(renderer,chev_x,chev_y,18,14,SDL_Color{22,46,66,255});
                outline(renderer,{chev_x,chev_y,18,14},acc_col);
                cache.draw_label(renderer,clash_view.direction_chevron,cutin.attacker_on_display_left ? ">" : "<",
                                 chev_x+1,chev_y+1,16,12,10,acc_col,true,false,true,false);
                cache.draw_label(renderer,cutin.display_left.name,"Player",
                                 lay.left_actor_name.x+15,lay.left_actor_name.y,lay.left_actor_name.w-25,lay.left_actor_name.h,11,l_col,true,rtl,false,false);
                cache.draw_label(renderer,cutin.display_right.name,"Rival",
                                 lay.right_actor_name.x+10,lay.right_actor_name.y,lay.right_actor_name.w-25,lay.right_actor_name.h,11,r_col,true,rtl,false,false);
            } else {
                cache.draw_label(renderer,cutin.display_left.name,"Player",
                                 lay.left_actor_name.x,lay.left_actor_name.y,lay.left_actor_name.w,lay.left_actor_name.h,11,l_col,true,rtl,false,false);
                cache.draw_label(renderer,cutin.display_right.name,"Rival",
                                 lay.right_actor_name.x,lay.right_actor_name.y,lay.right_actor_name.w,lay.right_actor_name.h,11,r_col,true,rtl,false,false);
            }
            if(clash_view.active) {
                const int sub_y=lay.left_portrait.bottom()+20;
                if(sub_y+16<=lay.progress_bar.y-2) {
                    const SDL_Color acc_col{clash_view.accent_color.r,clash_view.accent_color.g,clash_view.accent_color.b,255};
                    const auto& atk_r=cutin.attacker_on_display_left ? lay.left_portrait : lay.right_portrait;
                    const auto& def_r=cutin.attacker_on_display_left ? lay.right_portrait : lay.left_portrait;
                    fill(renderer,atk_r.x,sub_y,atk_r.w,15,SDL_Color{24,52,72,255});
                    outline(renderer,{atk_r.x,sub_y,atk_r.w,15},gold);
                    cache.draw_label(renderer,clash_view.move_power_pill,
                                     atk_r.x+2,sub_y+1,std::max(12,atk_r.w-4),13,9,gold,true,rtl,true,false);
                    fill(renderer,def_r.x,sub_y,def_r.w,15,SDL_Color{20,44,62,255});
                    outline(renderer,{def_r.x,sub_y,def_r.w,15},acc_col);
                    cache.draw_label(renderer,clash_view.clash_delta_tag,
                                     def_r.x+2,sub_y+1,std::max(12,def_r.w-4),13,9,acc_col,true,rtl,true,false);
                }
            }
            const std::wstring l_st=cutin.display_left.lv_label+L" \u00B7 "+cutin.display_left.guts_label;
            const std::wstring r_st=cutin.display_right.lv_label+L" \u00B7 "+cutin.display_right.guts_label;
            cache.draw_label(renderer,l_st,"Lv/Guts",
                             lay.left_actor_stats.x,lay.left_actor_stats.y,lay.left_actor_stats.w,lay.left_actor_stats.h,10,paper,false,rtl,false,false);
            cache.draw_label(renderer,r_st,"Lv/Guts",
                             lay.right_actor_stats.x,lay.right_actor_stats.y,lay.right_actor_stats.w,lay.right_actor_stats.h,10,paper,false,rtl,false,false);

            const int mid_x=lay.primary_bar.x,mid_w=lay.primary_bar.w;
            const int lane_y=lay.primary_bar.y,lane_h=lay.primary_bar.h;
            fill(renderer,mid_x,lane_y,mid_w,lane_h,SDL_Color{20,40,56,255});
            if(cutin.is_ball_flight_beat) {
                const int travel=std::max(20,mid_w-20);
                const int raw_pos=(travel*static_cast<int>(cutin.progress_pct))/100;
                const int ball_x=rtl ? (mid_x+mid_w-10-raw_pos) : (mid_x+10+raw_pos);
                const int max_tail=cutin.has_flame_trail ? 72 : 44;
                const int trail_x=rtl ? ball_x : std::max(mid_x+2,ball_x-max_tail);
                const int trail_w=std::min(max_tail,rtl ? (mid_x+mid_w-2-ball_x) : (ball_x-trail_x));
                if(trail_w>0) {
                    if(cutin.has_flame_trail) {
                        fill(renderer,trail_x,lane_y+1,trail_w,lane_h-2,SDL_Color{222,74,34,255});
                        fill(renderer,rtl ? ball_x : std::max(trail_x,ball_x-(trail_w*2)/3),
                             lane_y+3,(trail_w*2)/3,std::max(2,lane_h-6),SDL_Color{255,182,58,255});
                    } else {
                        fill(renderer,trail_x,lane_y+2,trail_w,std::max(2,lane_h-4),SDL_Color{112,226,246,255});
                    }
                }
                outline(renderer,{mid_x,lane_y,mid_w,lane_h},bcol);
                fill(renderer,ball_x-4,lane_y+1,8,std::max(4,lane_h-2),ink);
                fill(renderer,ball_x-3,lane_y+2,6,std::max(2,lane_h-4),
                     cutin.has_flame_trail ? SDL_Color{255,238,162,255} : paper);
            } else {
                const int l_w=(mid_w*static_cast<int>(cutin.left_power_pct))/100;
                fill(renderer,mid_x,lane_y,l_w,lane_h,cutin.display_left.is_home ? home : away);
                fill(renderer,mid_x+l_w,lane_y,mid_w-l_w,lane_h,cutin.display_right.is_home ? home : away);
                outline(renderer,{mid_x,lane_y,mid_w,lane_h},gold);
                if(cutin.hitstop_active) {
                    const int clash_x=mid_x+l_w;
                    fill(renderer,clash_x-2,lane_y-2,4,lane_h+4,SDL_Color{255,252,220,255});
                    fill(renderer,clash_x-6,lane_y+lane_h/2-1,12,2,gold);
                }
            }

            fill(renderer,lay.guts_bar.x,lay.guts_bar.y,lay.guts_bar.w,lay.guts_bar.h,SDL_Color{18,34,48,255});
            const int gl_w=(lay.guts_bar.w*static_cast<int>(cutin.left_guts_pct))/100;
            fill(renderer,lay.guts_bar.x,lay.guts_bar.y,gl_w,lay.guts_bar.h,SDL_Color{54,196,136,255});
            fill(renderer,lay.guts_bar.x+gl_w,lay.guts_bar.y,lay.guts_bar.w-gl_w,lay.guts_bar.h,SDL_Color{224,148,54,255});
            fill(renderer,lay.guts_bar.x+gl_w-1,lay.guts_bar.y,2,lay.guts_bar.h,paper);
            outline(renderer,{lay.guts_bar.x,lay.guts_bar.y,lay.guts_bar.w,lay.guts_bar.h},SDL_Color{88,144,166,255});

            const std::wstring clash_summary=cutin.impact_callout.empty()
                ? (cutin.power_line+L" \u00B7 "+cutin.guts_clash_line)
                : (cutin.power_line+L" \u00B7 "+cutin.impact_callout);
            cache.draw_label(renderer,clash_summary,"Clash Power",
                             lay.power_line.x,lay.power_line.y,lay.power_line.w,lay.power_line.h,10,gold,true,rtl,true,false);

            if(ribbon.visible && lay.telemetry_ribbon.valid() && lay.outcome_pill.valid() && lay.stamina_strip.valid()) {
                SDL_Color out_bg{20,60,84,255};
                SDL_Color out_bd{112,226,246,255};
                SDL_Color out_acc{112,226,246,255};
                SDL_Color out_fg=paper;
                switch(ribbon.outcome_kind) {
                case ClassicDuelCutInOutcomeKind::keeper_catch:
                    out_bg=SDL_Color{18,74,56,255};
                    out_bd=SDL_Color{110,235,168,255};
                    out_acc=SDL_Color{110,235,168,255};
                    out_fg=SDL_Color{214,255,232,255};
                    break;
                case ClassicDuelCutInOutcomeKind::keeper_punch:
                    out_bg=SDL_Color{84,60,20,255};
                    out_bd=gold;
                    out_acc=SDL_Color{255,218,110,255};
                    out_fg=gold;
                    break;
                case ClassicDuelCutInOutcomeKind::keeper_parry:
                    out_bg=SDL_Color{104,40,32,255};
                    out_bd=SDL_Color{255,186,86,255};
                    out_acc=SDL_Color{255,186,86,255};
                    out_fg=SDL_Color{255,228,178,255};
                    break;
                case ClassicDuelCutInOutcomeKind::special_charge:
                    out_bg=SDL_Color{110,34,30,255};
                    out_bd=gold;
                    out_acc=SDL_Color{255,182,58,255};
                    out_fg=gold;
                    break;
                case ClassicDuelCutInOutcomeKind::goal:
                    out_bg=SDL_Color{126,38,30,255};
                    out_bd=gold;
                    out_acc=SDL_Color{255,244,188,255};
                    out_fg=gold;
                    break;
                case ClassicDuelCutInOutcomeKind::breakthrough:
                case ClassicDuelCutInOutcomeKind::ball_flight:
                case ClassicDuelCutInOutcomeKind::none:
                default:
                    break;
                }
                const auto& op=lay.outcome_pill;
                fill(renderer,op.x,op.y,op.w,op.h,out_bg);
                outline(renderer,{op.x,op.y,op.w,op.h},out_bd);
                const int acc_x=rtl ? (op.right()-4) : (op.x+2);
                fill(renderer,acc_x,op.y+2,2,std::max(4,op.h-4),out_acc);
                cache.draw_label(renderer,ribbon.outcome_badge,
                                 op.x+5,op.y+1,std::max(12,op.w-10),std::max(8,op.h-2),
                                 10,out_fg,true,rtl,true,false);

                const auto& ss=lay.stamina_strip;
                fill(renderer,ss.x,ss.y,ss.w,ss.h,SDL_Color{18,34,48,255});
                const int split_w=(std::max(4,ss.w-2)*static_cast<int>(cutin.left_guts_pct))/100;
                fill(renderer,ss.x+1,ss.bottom()-3,split_w,2,SDL_Color{54,196,136,255});
                fill(renderer,ss.x+1+split_w,ss.bottom()-3,std::max(0,ss.w-2-split_w),2,SDL_Color{224,148,54,255});
                outline(renderer,{ss.x,ss.y,ss.w,ss.h},SDL_Color{88,144,166,255});
                cache.draw_label(renderer,ribbon.stamina_comparison_label,"ATK 50% · GK 50%",
                                 ss.x+4,ss.y+1,std::max(12,ss.w-8),std::max(8,ss.h-4),
                                 10,paper,true,rtl,true,false);
            }

            fill(renderer,lay.progress_bar.x,lay.progress_bar.y,lay.progress_bar.w,lay.progress_bar.h,SDL_Color{18,36,50,255});
            const int fill_w=(lay.progress_bar.w*static_cast<int>(cutin.progress_pct))/100;
            const int fill_x=rtl ? (lay.progress_bar.x+lay.progress_bar.w-fill_w) : lay.progress_bar.x;
            if(fill_w>0)fill(renderer,fill_x,lay.progress_bar.y,fill_w,lay.progress_bar.h,bcol);
            outline(renderer,{lay.progress_bar.x,lay.progress_bar.y,lay.progress_bar.w,lay.progress_bar.h},SDL_Color{78,120,144,255});
            cache.draw_label(renderer,cutin.controls_hint,"Z/Enter: Skip | Tab: Speed | X: Clear",
                             lay.controls_hint.x,lay.controls_hint.y,lay.controls_hint.w,lay.controls_hint.h,
                             10,SDL_Color{187,212,198,255},false,rtl,false,false);
        } else if(duel.active) {
            ClassicDuelClashOutcomeInput clash_in{};
            clash_in.active=clash_rebirth_fx;
            clash_in.is_keeper_duel=duel.is_keeper_duel;
            clash_in.is_special_move=duel.is_special_move;
            clash_in.goal_celebration=duel.goal_celebration;
            clash_in.attacker_on_display_left=duel.display_left.is_attacker;
            clash_in.left_is_home=duel.display_left.is_home;
            clash_in.attacker_power=duel.display_left.is_attacker ? duel.display_left.power : duel.display_right.power;
            clash_in.defender_power=duel.display_left.is_attacker ? duel.display_right.power : duel.display_left.power;
            clash_in.left_power_pct=duel.left_power_pct;
            clash_in.stage_zero_based=match.extras.selected_campaign_stage();
            clash_in.sprite_pack=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
            clash_in.language=match.language;
            const auto clash_view=build_classic_duel_clash_outcome_view(clash_in);

            const int bx=pitch.x+14,by=pitch.y+10,bw=pitch.w-28,bh=clash_view.active ? 158 : 134;
            const SDL_Color bcol=(duel.goal_celebration || duel.is_special_move)
                ? gold
                : (clash_view.active
                    ? SDL_Color{clash_view.accent_color.r,clash_view.accent_color.g,clash_view.accent_color.b,255}
                    : paper);
            fill(renderer,bx,by,bw,bh,ink);
            outline(renderer,{bx,by,bw,bh},bcol);
            outline(renderer,{bx+3,by+3,bw-6,bh-6},duel.is_special_move ? away : SDL_Color{76,120,140,255});
            if(clash_view.active) {
                const SDL_Color acc_col{clash_view.accent_color.r,clash_view.accent_color.g,clash_view.accent_color.b,255};
                const int ew=static_cast<int>(clash_view.active_edge_thickness_px);
                const int ex=clash_view.active_edge_on_right ? (bx+bw-1-ew) : (bx+1);
                fill(renderer,ex,by+4,ew,std::max(8,bh-8),acc_col);
            }
            int top_y=by+6;
            if(duel.goal_celebration && !duel.goal_header.empty()) {
                fill(renderer,bx+12,top_y,bw-24,20,SDL_Color{128,42,32,255});
                outline(renderer,{bx+12,top_y,bw-24,20},gold);
                cache.draw_label(renderer,duel.goal_header,"GOAL!!",bx+16,top_y+2,bw-32,16,13,gold,true,rtl,true,false);
                top_y+=22;
            }
            constexpr int p_size=64;
            fill(renderer,bx+9,top_y+5,p_size+2,p_size+2,ink);
            fill(renderer,bx+bw-11-p_size,top_y+5,p_size+2,p_size+2,ink);
            const auto* spr=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
            const auto surf_l=match.story.render_portrait_surface(duel.display_left.portrait,ClassicPixelFormat::bgra8888,2,spr);
            const auto surf_r=match.story.render_portrait_surface(duel.display_right.portrait,ClassicPixelFormat::bgra8888,2,spr);
            cache.draw_portrait_surface(renderer,2u,surf_l,bx+10,top_y+6,p_size);
            cache.draw_portrait_surface(renderer,3u,surf_r,bx+bw-10-p_size,top_y+6,p_size);
            if(clash_view.active) {
                const int role_y=top_y+6+p_size+3;
                const struct { int x; const std::wstring& txt; } roles[2]{
                    {bx+10,clash_view.left_role_badge},
                    {bx+bw-10-p_size,clash_view.right_role_badge},
                };
                for(const auto& rb:roles) {
                    fill(renderer,rb.x,role_y,p_size,15,SDL_Color{20,46,64,255});
                    outline(renderer,{rb.x,role_y,p_size,15},SDL_Color{92,152,180,255});
                    cache.draw_label(renderer,rb.txt,rb.x+2,role_y+1,p_size-4,13,9,paper,true,rtl,true,false);
                }
            }

            const int mid_x=bx+10+p_size+10;
            const int mid_w=std::max(140,bw-20-(p_size+10)*2);
            const int half_w=(mid_w-8)/2;
            if(duel.is_special_move && !duel.special_move_badge.empty()) {
                const int ax=rtl ? (mid_x+half_w+8) : mid_x;
                const int sx=rtl ? mid_x : (mid_x+half_w+8);
                fill(renderer,ax,top_y+2,half_w,20,SDL_Color{28,62,82,255});
                outline(renderer,{ax,top_y+2,half_w,20},gold);
                cache.draw_label(renderer,duel.action_badge,"Action",ax+3,top_y+4,half_w-6,16,11,paper,true,rtl,true,false);
                fill(renderer,sx,top_y+2,half_w,20,SDL_Color{118,38,34,255});
                outline(renderer,{sx,top_y+2,half_w,20},gold);
                cache.draw_label(renderer,duel.special_move_badge,"Special",sx+3,top_y+4,half_w-6,16,11,gold,true,rtl,true,false);
            } else {
                fill(renderer,mid_x,top_y+2,mid_w,20,SDL_Color{28,62,82,255});
                outline(renderer,{mid_x,top_y+2,mid_w,20},gold);
                cache.draw_label(renderer,duel.action_badge,"Action",mid_x+4,top_y+4,mid_w-8,16,12,gold,true,rtl,true,false);
            }
            const int row_y=top_y+25;
            const SDL_Color l_col=duel.display_left.is_home ? SDL_Color{132,212,252,255} : SDL_Color{255,164,152,255};
            const SDL_Color r_col=duel.display_right.is_home ? SDL_Color{132,212,252,255} : SDL_Color{255,164,152,255};
            if(clash_view.active && half_w>=68) {
                draw_sdl_kit_chip(renderer,mid_x,row_y+2,8,4,10,clash_view.display_left_kit,SDL_Color{214,226,236,255});
                draw_sdl_kit_chip(renderer,mid_x+mid_w-12,row_y+2,8,4,10,clash_view.display_right_kit,SDL_Color{214,226,236,255});
                const int chev_x=mid_x+half_w-5;
                const SDL_Color acc_col{clash_view.accent_color.r,clash_view.accent_color.g,clash_view.accent_color.b,255};
                fill(renderer,chev_x,row_y+1,18,14,SDL_Color{22,46,66,255});
                outline(renderer,{chev_x,row_y+1,18,14},acc_col);
                cache.draw_label(renderer,clash_view.direction_chevron,duel.display_left.is_attacker ? ">" : "<",
                                 chev_x+1,row_y+2,16,12,10,acc_col,true,false,true,false);
                cache.draw_label(renderer,duel.display_left.name,"Player",mid_x+15,row_y,half_w-25,18,12,l_col,true,rtl,false,false);
                cache.draw_label(renderer,duel.display_right.name,"Rival",mid_x+half_w+16,row_y,half_w-25,18,12,r_col,true,rtl,false,false);
            } else {
                cache.draw_label(renderer,duel.display_left.name,"Player",mid_x,row_y,half_w,18,12,l_col,true,rtl,false,false);
                cache.draw_label(renderer,duel.display_right.name,"Rival",mid_x+half_w+8,row_y,half_w,18,12,r_col,true,rtl,false,false);
            }
            const std::wstring l_st=duel.display_left.lv_label+L" \u00B7 "+duel.display_left.guts_label;
            const std::wstring r_st=duel.display_right.lv_label+L" \u00B7 "+duel.display_right.guts_label;
            cache.draw_label(renderer,l_st,"Lv/Guts",mid_x,row_y+18,half_w,16,11,paper,false,rtl,false,false);
            cache.draw_label(renderer,r_st,"Lv/Guts",mid_x+half_w+8,row_y+18,half_w,16,11,paper,false,rtl,false,false);
            const int bar_y=clash_view.active ? (by+bh-54) : (by+bh-36);
            const int bar_h=10;
            fill(renderer,mid_x,bar_y,mid_w,bar_h,SDL_Color{24,44,58,255});
            const int l_w=(mid_w*static_cast<int>(duel.left_power_pct))/100;
            fill(renderer,mid_x,bar_y,l_w,bar_h,duel.display_left.is_home ? home : away);
            fill(renderer,mid_x+l_w,bar_y,mid_w-l_w,bar_h,duel.display_right.is_home ? home : away);
            outline(renderer,{mid_x,bar_y,mid_w,bar_h},gold);
            cache.draw_label(renderer,duel.power_clash_label,"Power Clash",mid_x,bar_y+11,mid_w,15,11,gold,true,rtl,true,false);
            if(clash_view.active) {
                const int rib_y=by+bh-25;
                const int rib_h=18;
                const int pwr_w=std::clamp((mid_w*38)/100,64,std::max(64,mid_w-88));
                const int out_w=std::max(60,mid_w-pwr_w-6);
                const int pwr_x=rtl ? (mid_x+out_w+6) : mid_x;
                const int out_x=rtl ? mid_x : (mid_x+pwr_w+6);
                const SDL_Color acc_col{clash_view.accent_color.r,clash_view.accent_color.g,clash_view.accent_color.b,255};
                fill(renderer,pwr_x,rib_y,pwr_w,rib_h,SDL_Color{24,52,72,255});
                outline(renderer,{pwr_x,rib_y,pwr_w,rib_h},gold);
                cache.draw_label(renderer,clash_view.move_power_pill,
                                 pwr_x+4,rib_y+2,std::max(12,pwr_w-8),rib_h-4,10,gold,true,rtl,true,false);

                fill(renderer,out_x,rib_y,out_w,rib_h,SDL_Color{22,42,60,255});
                outline(renderer,{out_x,rib_y,out_w,rib_h},acc_col);
                fill(renderer,rtl ? (out_x+out_w-4) : (out_x+2),rib_y+2,2,rib_h-4,acc_col);
                cache.draw_label(renderer,clash_view.outcome_pill,
                                 out_x+5,rib_y+2,std::max(12,out_w-10),rib_h-4,10,acc_col,true,rtl,true,false);
            }
        }
        const auto pbanner=match.extras.build_period_banner(state,match.flow,match.language);
        const auto pk_card=match.extras.build_penalty_shootout_view(
            state,match.flow,match.language,match.mod_manager.name_overrides(match.language),&match.content);
        const auto sp=match.extras.build_set_piece_hud(state,match.flow,match.language);
        const auto spsv_top=build_classic_set_piece_selector_view(state,match.language,match.preview_restart_kind);
        if(!cutin.active && !duel.active && !pbanner.active && !pk_card.active && (sp.active || spsv_top.active)) {
            const bool rich_sp=!sp.show_pk_strip && spsv_top.active;
            const int bx=pitch.x+20,by=pitch.y+8,bw=pitch.w-40,bh=sp.show_pk_strip ? 72 : (rich_sp ? 54 : 34);
            const SDL_Color bd_col=sp.show_pk_strip ? gold : SDL_Color{96,214,152,255};
            fill(renderer,bx,by,bw,bh,ink);
            outline(renderer,{bx,by,bw,bh},bd_col);
            outline(renderer,{bx+2,by+2,bw-4,bh-4},SDL_Color{64,104,124,255});
            fill(renderer,rtl ? (bx+bw-4) : (bx+1),by+3,3,bh-6,bd_col);

            constexpr int badge_w=122,own_w=64;
            const int badge_x=rtl ? (bx+bw-8-badge_w) : (bx+8);
            const int own_x=rtl ? (bx+8) : (bx+bw-8-own_w);
            const int det_x=rtl ? (own_x+own_w+6) : (badge_x+badge_w+6);
            const int det_w=std::max(80,bw-16-badge_w-own_w-12);
            const std::wstring& top_badge=rich_sp ? spsv_top.type_badge : sp.set_piece_badge;
            const std::wstring& top_detail=rich_sp ? spsv_top.detail_line : sp.detail_line;
            const std::wstring& top_owner=rich_sp ? spsv_top.owner_badge : sp.owner_badge;
            fill(renderer,badge_x,by+5,badge_w,22,
                 sp.show_pk_strip ? SDL_Color{108,36,42,255} : SDL_Color{22,68,52,255});
            outline(renderer,{badge_x,by+5,badge_w,22},bd_col);
            cache.draw_label(renderer,top_badge,
                             badge_x+3,by+7,badge_w-6,18,11,gold,true,rtl,true,false);
            cache.draw_label(renderer,top_detail,"Set Piece",det_x,by+7,det_w,18,11,paper,false,rtl,false,false);
            fill(renderer,own_x,by+5,own_w,22,SDL_Color{24,52,70,255});
            outline(renderer,{own_x,by+5,own_w,22},SDL_Color{112,174,186,255});
            cache.draw_label(renderer,top_owner,
                             own_x+3,by+7,own_w-6,18,11,SDL_Color{187,232,226,255},true,rtl,true,false);
            if(rich_sp) {
                const int sub_y=by+30;
                constexpr int arc_w=108;
                const int arc_x=rtl ? (bx+8) : (bx+bw-8-arc_w);
                const int tk_x=rtl ? (arc_x+arc_w+6) : (bx+8);
                const int tk_w=std::max(120,bw-16-arc_w-6);
                fill(renderer,tk_x,sub_y,tk_w,18,SDL_Color{16,38,52,255});
                outline(renderer,{tk_x,sub_y,tk_w,18},SDL_Color{62,102,122,255});
                cache.draw_label(renderer,spsv_top.taker_pill+L"  \u00B7  "+spsv_top.strategy_pill,
                                 ascii_text(spsv_top.taker_pill),
                                 tk_x+5,sub_y+1,tk_w-10,16,10,gold,true,rtl,false,false);
                fill(renderer,arc_x,sub_y,arc_w,18,SDL_Color{20,58,76,255});
                outline(renderer,{arc_x,sub_y,arc_w,18},SDL_Color{72,224,255,255});
                cache.draw_label(renderer,spsv_top.pitch_hint_label,
                                 arc_x+3,sub_y+1,arc_w-6,16,10,SDL_Color{174,238,255,255},true,rtl,true,false);
            }

            if(sp.show_pk_strip) {
                const int pk_y=by+34;
                const int score_w=82;
                const int score_x=bx+(bw-score_w)/2;
                fill(renderer,score_x,pk_y+2,score_w,22,SDL_Color{28,58,76,255});
                outline(renderer,{score_x,pk_y+2,score_w,22},gold);
                cache.draw_label(renderer,sp.pk_score_line,
                                 score_x+3,pk_y+4,score_w-6,18,11,gold,true,rtl,true,false);

                constexpr int pip_s=18,pip_gap=3,tag_w=46;
                const int l_tag_x=bx+10;
                const int l_pips_x=l_tag_x+tag_w+4;
                cache.draw_label(renderer,sp.left_team_tag,"HOME",l_tag_x,pk_y+4,tag_w,18,11,
                                 rtl ? SDL_Color{255,168,156,255} : SDL_Color{142,218,255,255},true,rtl,true,false);
                for(std::size_t i=0u;i<5u;++i) {
                    const auto pk=sp.display_left_pips[i];
                    const auto tst=(pk==ClassicPkPipKind::scored) ? ClassicPkTallyState::scored
                        : (pk==ClassicPkPipKind::missed ? ClassicPkTallyState::missed : ClassicPkTallyState::pending);
                    draw_sdl_pk_pip(renderer,cache,nullptr,l_pips_x+static_cast<int>(i)*(pip_s+pip_gap),pk_y+4,pip_s,tst,false);
                }

                const int r_tag_x=bx+bw-10-tag_w;
                const int r_pips_x=r_tag_x-4-(5*pip_s+4*pip_gap);
                cache.draw_label(renderer,sp.right_team_tag,"AWAY",r_tag_x,pk_y+4,tag_w,18,11,
                                 rtl ? SDL_Color{142,218,255,255} : SDL_Color{255,168,156,255},true,rtl,true,false);
                for(std::size_t i=0u;i<5u;++i) {
                    const auto pk=sp.display_right_pips[i];
                    const auto tst=(pk==ClassicPkPipKind::scored) ? ClassicPkTallyState::scored
                        : (pk==ClassicPkPipKind::missed ? ClassicPkTallyState::missed : ClassicPkTallyState::pending);
                    draw_sdl_pk_pip(renderer,cache,nullptr,r_pips_x+static_cast<int>(i)*(pip_s+pip_gap),pk_y+4,pip_s,tst,false);
                }
            }
        }
        const auto spb=match.extras.build_special_move_banner(
            state,match.content,match.language,match.mod_manager.name_overrides(match.language));
        if(!pbanner.active && spb.active) {
            const int bx=pitch.x+10,by=pitch.y+pitch.h-98,bw=pitch.w-20,bh=88;
            const SDL_Color bd_col=spb.affordable ? gold : SDL_Color{240,108,104,255};
            fill(renderer,bx,by,bw,bh,ink);
            outline(renderer,{bx,by,bw,bh},bd_col);
            outline(renderer,{bx+2,by+2,bw-4,bh-4},spb.affordable ? SDL_Color{178,66,54,255} : SDL_Color{140,42,46,255});
            fill(renderer,bx+6,by+25,bw-12,2,SDL_Color{48,88,108,255});
            fill(renderer,bx+6,by+bh-22,bw-12,2,SDL_Color{48,88,108,255});

            constexpr int p_size=64;
            const int px_port=rtl ? (bx+bw-8-p_size) : (bx+8);
            const auto* spr=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
            outline(renderer,{px_port-1,by+11,p_size+2,p_size+2},bd_col);
            cache.draw_portrait_surface(
                renderer,4u,match.story.render_portrait_surface(spb.portrait,ClassicPixelFormat::bgra8888,2,spr),
                px_port,by+12,p_size);

            const int tx=rtl ? (bx+10) : (px_port+p_size+10);
            const int tw=std::max(160,bw-20-p_size-8);
            constexpr int badge_w=112,tag_w=166;
            const int bdg_x=rtl ? tx : (tx+tw-badge_w);
            const int hdr_x=rtl ? (tx+badge_w+6) : tx;
            const int hdr_w=std::max(150,tw-badge_w-6);

            const int tag_x=rtl ? (hdr_x+hdr_w-tag_w) : hdr_x;
            const int act_x=rtl ? hdr_x : (hdr_x+tag_w+6);
            const int act_w=std::max(40,hdr_w-tag_w-6);
            fill(renderer,tag_x,by+5,tag_w,18,SDL_Color{116,38,38,255});
            outline(renderer,{tag_x,by+5,tag_w,18},gold);
            cache.draw_label(renderer,spb.dramatic_header,"SIGNATURE TECHNIQUE",
                             tag_x+3,by+7,tag_w-6,15,9,gold,true,rtl,true,false);
            cache.draw_label(renderer,spb.actor_name,"Actor",act_x,by+6,act_w,16,11,
                             SDL_Color{187,224,240,255},true,rtl,false,false);

            const SDL_Color st_bg=spb.affordable ? SDL_Color{22,82,56,255} : SDL_Color{104,28,34,255};
            const SDL_Color st_fg=spb.affordable ? SDL_Color{190,255,212,255} : SDL_Color{255,198,196,255};
            fill(renderer,bdg_x,by+6,badge_w,18,st_bg);
            outline(renderer,{bdg_x,by+6,badge_w,18},bd_col);
            cache.draw_label(renderer,spb.status_badge,
                             bdg_x+3,by+7,badge_w-6,16,10,st_fg,true,rtl,true,false);

            const int move_w=std::max(80,tw/2-6);
            const int cost_w=tw-move_w-6;
            const int move_x=rtl ? (tx+cost_w+6) : tx;
            const int cost_x=rtl ? tx : (tx+move_w+6);
            cache.draw_label(renderer,spb.move_name,"Special Move",move_x,by+29,move_w,22,14,gold,true,rtl,false,false);
            fill(renderer,cost_x,by+29,cost_w,22,SDL_Color{20,46,64,255});
            outline(renderer,{cost_x,by+29,cost_w,22},bd_col);
            cache.draw_label(renderer,spb.cost_pill_text,"Cost Guts",cost_x+4,by+31,cost_w-8,18,11,
                             spb.affordable ? SDL_Color{180,248,208,255} : SDL_Color{255,176,168,255},true,rtl,true,false);

            cache.draw_label(renderer,spb.cutscene_strip,"Dramatic Strip",tx,by+bh-20,tw,16,10,paper,false,rtl,false,false);
        }
        if(!pbanner.active && !spb.active && match.extras.preview_xp_card()) {
            const auto xp=match.extras.build_xp_progression_card(
                state,match.flow,match.content,match.language,match.mod_manager.name_overrides(match.language));
            if(xp.active) {
                draw_sdl_xp_card_box(renderer,cache,rtl,xp,pitch.x+24,pitch.y+pitch.h-168,pitch.w-48,106);
            }
        }
        const bool stats_tab=tactics_active(match) && match.tactics_ui.tab==ClassicTacticsTab::match_stats;
        if(!pbanner.active && !spb.active && !match.extras.preview_xp_card() &&
           (match.extras.preview_match_stats() || stats_tab)) {
            const auto ms=match.extras.build_match_stats_summary(state,match.stats,match.flow,match.language,stats_tab);
            if(ms.active) {
                const bool show_ht=ms.is_halftime;
                const auto hg_opt=(!ms.is_preview && session.score) ? std::optional<std::uint8_t>{session.score->left_goals} : std::nullopt;
                const auto ag_opt=(!ms.is_preview && session.score) ? std::optional<std::uint8_t>{session.score->right_goals} : std::nullopt;
                const auto glog=match.extras.build_goal_log_view(
                    match.language,match.mod_manager.name_overrides(match.language),
                    match.extras.preview_match_stats() && match.extras.goal_log().events().empty(),
                    hg_opt,ag_opt);
                const bool show_badges=match.extras.preview_match_stats() && !glog.milestone_badges.empty();
                const int bx=pitch.x+16,by=show_ht ? (pitch.y+12) : (pitch.y+46);
                const int bw=pitch.w-32,bh=(show_ht ? 222 : 244)+(show_badges ? 30 : 0);
                fill(renderer,bx,by,bw,bh,ink);
                outline(renderer,{bx,by,bw,bh},gold);
                outline(renderer,{bx+2,by+2,bw-4,bh-4},SDL_Color{78,128,148,255});
                cache.draw_label(renderer,ms.title,"MATCH STATS",bx+12,by+8,bw-24,22,16,gold,true,rtl,true,false);
                cache.draw_label(renderer,ms.subtitle,"Score",bx+12,by+31,bw-24,18,13,paper,true,rtl,true,false);
                const int sx=bx+16,sw=bw-32;
                const int side_w=std::max(84,(sw-160)/2);
                const int mid_w=sw-side_w*2-8;
                const int l_x=sx,m_x=sx+side_w+4,r_x=sx+sw-side_w;
                const SDL_Color lh_c=rtl ? SDL_Color{255,158,146,255} : SDL_Color{132,212,252,255};
                const SDL_Color rh_c=rtl ? SDL_Color{132,212,252,255} : SDL_Color{255,158,146,255};
                const int hdr_y=by+52;
                constexpr int acc_w=92;
                const int hdr_w=std::max(40,side_w-acc_w-4);
                cache.draw_label(renderer,ms.display_left_header,"LEFT",l_x,hdr_y,hdr_w,16,12,lh_c,true,rtl,true,false);
                if(!ms.display_left_shot_accuracy_badge.empty()) {
                    const int la_x=l_x+side_w-acc_w;
                    fill(renderer,la_x,hdr_y,acc_w,16,SDL_Color{20,44,60,255});
                    if(const auto lacc=rtl ? ms.away_shot_accuracy_pct : ms.home_shot_accuracy_pct) {
                        const int aw=(std::max(0,acc_w-4)*static_cast<int>(std::min<std::uint8_t>(*lacc,100u)))/100;
                        const int ax=rtl ? (la_x+acc_w-2-aw) : (la_x+2);
                        fill(renderer,ax,hdr_y+13,aw,2,lh_c);
                    }
                    outline(renderer,{la_x,hdr_y,acc_w,16},lh_c);
                    cache.draw_label(renderer,ms.display_left_shot_accuracy_badge,
                                     la_x+2,hdr_y+1,acc_w-4,13,10,lh_c,true,rtl,true,false);
                }
                cache.draw_label(renderer,ms.shot_accuracy_section_label,"Shot Acc",m_x,hdr_y+1,mid_w,14,10,gold,true,rtl,true,false);
                if(!ms.display_right_shot_accuracy_badge.empty()) {
                    fill(renderer,r_x,hdr_y,acc_w,16,SDL_Color{20,44,60,255});
                    if(const auto racc=rtl ? ms.home_shot_accuracy_pct : ms.away_shot_accuracy_pct) {
                        const int aw=(std::max(0,acc_w-4)*static_cast<int>(std::min<std::uint8_t>(*racc,100u)))/100;
                        const int ax=rtl ? (r_x+acc_w-2-aw) : (r_x+2);
                        fill(renderer,ax,hdr_y+13,aw,2,rh_c);
                    }
                    outline(renderer,{r_x,hdr_y,acc_w,16},rh_c);
                    cache.draw_label(renderer,ms.display_right_shot_accuracy_badge,
                                     r_x+2,hdr_y+1,acc_w-4,13,10,rh_c,true,rtl,true,false);
                }
                cache.draw_label(renderer,ms.display_right_header,"RIGHT",r_x+acc_w+4,hdr_y,hdr_w,16,12,rh_c,true,rtl,true,false);
                fill(renderer,sx,hdr_y+18,sw,1,SDL_Color{80,104,116,255});
                const SDL_Color l_bar=rtl ? away : home;
                const SDL_Color r_bar=rtl ? home : away;
                const int row_step=show_ht ? 27 : 31;
                for(std::size_t ri=0u;ri<5u;++ri) {
                    const auto& row=ms.rows[ri];
                    const int ry=hdr_y+23+static_cast<int>(ri)*row_step;
                    cache.draw_label(renderer,row.display_left_text,l_x,ry,side_w,16,12,paper,true,rtl,true,false);
                    cache.draw_label(renderer,row.label,"Stat",m_x,ry,mid_w,16,11,SDL_Color{196,222,212,255},false,rtl,true,false);
                    cache.draw_label(renderer,row.display_right_text,r_x,ry,side_w,16,12,paper,true,rtl,true,false);
                    const int bar_y=ry+17,bar_h=5;
                    const int lw=(sw*static_cast<int>(row.display_left_pct))/100;
                    fill(renderer,sx,bar_y,lw,bar_h,l_bar);
                    fill(renderer,sx+lw,bar_y,sw-lw,bar_h,r_bar);
                    fill(renderer,sx+sw/2-1,bar_y-1,2,bar_h+2,gold);
                }
                if(show_badges && !glog.milestone_badges.empty()) {
                    const int mbx=bx+16,mby=by+(show_ht ? 220 : 242),mbw=bw-32,mbh=22;
                    const bool g_rtl=glog.right_to_left;
                    const std::size_t count=std::min<std::size_t>(glog.milestone_badges.size(),2u);
                    constexpr int gap=6;
                    const int pill_w=std::min(176,(mbw-gap*static_cast<int>(count-1u))/static_cast<int>(count));
                    const int total_w=pill_w*static_cast<int>(count)+gap*static_cast<int>(count-1u);
                    const int start_x=mbx+(mbw-total_w)/2;
                    for(std::size_t i=0u;i<count;++i) {
                        const std::size_t idx=g_rtl ? (count-1u-i) : i;
                        const int px=start_x+static_cast<int>(i)*(pill_w+gap);
                        fill(renderer,px,mby,pill_w,mbh,SDL_Color{20,76,56,255});
                        outline(renderer,{px,mby,pill_w,mbh},gold);
                        outline(renderer,{px+2,mby+2,pill_w-4,mbh-4},SDL_Color{104,224,158,255});
                        cache.draw_label(renderer,glog.milestone_badges[idx],
                                         px+4,mby+3,pill_w-8,mbh-6,11,SDL_Color{255,236,154,255},true,g_rtl,true,false);
                    }
                }
            }
        }
        {
            const bool sub_tactics=tactics_active(match) && match.tactics_ui.tab==ClassicTacticsTab::substitution;
            if(!pbanner.active && !spb.active && !match.extras.preview_xp_card() && !match.extras.preview_match_stats() &&
               (sub_tactics || match.extras.preview_subs())) {
                const auto subs=match.extras.build_substitution_overlay_view(
                    state,match.bench,match.content,sub_tactics,
                    match.tactics_ui.selecting_bench,
                    match.tactics_ui.cursor_slot,
                    static_cast<std::uint8_t>(match.tactics_ui.bench_cursor),
                    match.language,match.mod_manager.name_overrides(match.language));
                if(subs.active) {
                    const ClassicSubPlayerCardRow* sel_st=subs.starters.empty() ? nullptr : &subs.starters.front();
                    for(const auto& row:subs.starters)if(row.selected){sel_st=&row;break;}
                    const ClassicSubPlayerCardRow* sel_bn=subs.reserves.empty() ? nullptr : &subs.reserves.front();
                    for(const auto& row:subs.reserves)if(row.selected){sel_bn=&row;break;}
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
                    const auto tdec=build_classic_tactics_drawer_decor_view(tdi,match.language);

                    const int bx=pitch.x+10,by=pitch.y+8,bw=pitch.w-20,bh=pitch.h-16;
                    fill(renderer,bx,by,bw,bh,ink);
                    outline(renderer,{bx,by,bw,bh},gold);
                    outline(renderer,{bx+2,by+2,bw-4,bh-4},SDL_Color{78,128,148,255});

                    constexpr int pill_w=160;
                    const int hdr_x=rtl ? (bx+12+pill_w+8) : (bx+12);
                    const int hdr_w=std::max(140,bw-24-pill_w-8);
                    const int pill_x=rtl ? (bx+12) : (bx+bw-12-pill_w);
                    cache.draw_label(renderer,subs.title,"Substitutions",hdr_x,by+5,hdr_w,18,13,gold,true,rtl,false,false);
                    fill(renderer,pill_x,by+5,pill_w,18,SDL_Color{22,74,56,255});
                    outline(renderer,{pill_x,by+5,pill_w,18},SDL_Color{96,214,152,255});
                    cache.draw_label(renderer,subs.subs_remaining_pill,"Subs Left",pill_x+4,by+6,pill_w-8,16,11,
                                     SDL_Color{196,255,214,255},true,rtl,true,false);
                    fill(renderer,bx+10,by+25,bw-20,1,SDL_Color{72,104,124,255});

                    // Substitution Bench Swap Strip (Starter <-> Bench preview)
                    if(tdec.has_swap_preview) {
                        constexpr int mid_w=82,sw_gap=6;
                        const int sw_w=(bw-24-mid_w-sw_gap*2)/2;
                        const int sw_y=by+28,sw_h=20;
                        const int l_x=bx+12,m_x=l_x+sw_w+sw_gap,r_x=m_x+mid_w+sw_gap;
                        const bool l_hi=(rtl ? tdec.selecting_bench : !tdec.selecting_bench);
                        const bool r_hi=(rtl ? !tdec.selecting_bench : tdec.selecting_bench);
                        const struct { int sx; const std::wstring& txt; std::uint8_t pct; bool hi; bool is_out; } chips[2]{
                            {l_x,tdec.display_left_swap_badge,tdec.display_left_stamina_pct,l_hi,!rtl},
                            {r_x,tdec.display_right_swap_badge,tdec.display_right_stamina_pct,r_hi,rtl},
                        };
                        for(const auto& c:chips) {
                            fill(renderer,c.sx,sw_y,sw_w,sw_h,c.hi ? SDL_Color{26,70,60,255} : SDL_Color{20,42,58,255});
                            outline(renderer,{c.sx,sw_y,sw_w,sw_h},c.hi ? gold : (c.is_out ? SDL_Color{110,162,196,255} : SDL_Color{88,186,142,255}));
                            if(c.hi)fill(renderer,rtl ? (c.sx+sw_w-3) : (c.sx+1),sw_y+2,2,sw_h-4,gold);
                            cache.draw_label(renderer,c.txt,c.sx+5,sw_y+1,sw_w-10,14,10,
                                             c.hi ? SDL_Color{255,244,196,255} : paper,c.hi,rtl,true,false);
                            const int mini_w=sw_w-10,mini_fw=(mini_w*static_cast<int>(c.pct))/100;
                            fill(renderer,c.sx+5,sw_y+sw_h-4,mini_w,2,SDL_Color{12,26,38,255});
                            if(mini_fw>0) {
                                fill(renderer,rtl ? (c.sx+5+mini_w-mini_fw) : (c.sx+5),sw_y+sw_h-4,mini_fw,2,
                                     c.pct<30u ? SDL_Color{224,78,78,255} : SDL_Color{72,216,148,255});
                            }
                        }
                        fill(renderer,m_x,sw_y,mid_w,sw_h,SDL_Color{34,54,40,255});
                        outline(renderer,{m_x,sw_y,mid_w,sw_h},gold);
                        cache.draw_label(renderer,tdec.swap_center_badge,
                                         m_x+2,sw_y+2,mid_w-4,16,10,gold,true,rtl,true,false);
                    }

                    const int col_w=(bw-32)/2;
                    const int lx=bx+12,rx=bx+bw-12-col_w;
                    const int col_y=by+50;
                    cache.draw_label(renderer,subs.display_left_header,"Left Column",lx,col_y,col_w,14,10,
                                     rtl ? SDL_Color{168,236,196,255} : SDL_Color{142,218,255,255},true,rtl,true,false);
                    cache.draw_label(renderer,subs.display_right_header,"Right Column",rx,col_y,col_w,14,10,
                                     rtl ? SDL_Color{142,218,255,255} : SDL_Color{168,236,196,255},true,rtl,true,false);

                    const int list_top=by+66;
                    const int list_h=std::max(210,bh-94);
                    const int row_stride=list_h/5;
                    const int rh=std::max(40,row_stride-4);
                    const struct { const std::vector<ClassicSubPlayerCardRow>& rows; int cx; } sub_cols[2]{
                        {subs.display_left,lx}, {subs.display_right,rx},
                    };
                    for(const auto& sc_col:sub_cols) {
                        for(std::size_t idx=0u;idx<sc_col.rows.size() && idx<5u;++idx) {
                            const auto& r=sc_col.rows[idx];
                            const int ry=list_top+static_cast<int>(idx)*row_stride;
                            const bool is_tired=(r.status==ClassicSubPlayerStatus::tired);
                            const bool is_subbed=(r.status==ClassicSubPlayerStatus::subbed || r.status==ClassicSubPlayerStatus::empty);
                            const SDL_Color card_bg=r.selected ? SDL_Color{28,58,76,255}
                                : (is_tired ? SDL_Color{54,26,32,255} : SDL_Color{18,40,54,255});
                            const SDL_Color card_bd=r.selected ? gold
                                : (is_tired ? SDL_Color{224,96,96,255}
                                : (is_subbed ? SDL_Color{92,108,118,255} : SDL_Color{78,138,128,255}));
                            fill(renderer,sc_col.cx,ry,col_w,rh,card_bg);
                            outline(renderer,{sc_col.cx,ry,col_w,rh},card_bd);
                            if(r.selected) {
                                outline(renderer,{sc_col.cx+1,ry+1,col_w-2,rh-2},gold);
                                fill(renderer,rtl ? (sc_col.cx+col_w-4) : (sc_col.cx+1),ry+2,3,rh-4,SDL_Color{255,208,84,255});
                            }
                            constexpr int pos_w=42,st_w=64;
                            const int pos_x=rtl ? (sc_col.cx+col_w-6-pos_w) : (sc_col.cx+6);
                            const int st_x=rtl ? (sc_col.cx+6) : (sc_col.cx+col_w-6-st_w);
                            const int nm_x=rtl ? (st_x+st_w+5) : (pos_x+pos_w+5);
                            const int nm_w=std::max(60,col_w-12-pos_w-st_w-10);
                            const SDL_Color pos_bg=r.is_gk ? SDL_Color{36,118,96,255} : SDL_Color{36,78,124,255};
                            fill(renderer,pos_x,ry+3,pos_w,14,pos_bg);
                            outline(renderer,{pos_x,ry+3,pos_w,14},SDL_Color{142,202,226,255});
                            cache.draw_label(renderer,r.pos_tag,pos_x+2,ry+3,pos_w-4,13,10,paper,true,rtl,true,false);
                            cache.draw_label(renderer,r.player_label,"Player",nm_x,ry+3,nm_w,14,11,
                                             is_subbed ? SDL_Color{156,172,180,255} : paper,true,rtl,false,false);
                            const SDL_Color st_bg=is_tired ? SDL_Color{128,34,38,255}
                                : (is_subbed ? SDL_Color{52,64,74,255} : SDL_Color{22,82,56,255});
                            const SDL_Color st_fg=is_tired ? SDL_Color{255,204,204,255}
                                : (is_subbed ? SDL_Color{180,194,202,255} : SDL_Color{190,255,212,255});
                            fill(renderer,st_x,ry+3,st_w,14,st_bg);
                            outline(renderer,{st_x,ry+3,st_w,14},card_bd);
                            cache.draw_label(renderer,r.status_badge,st_x+2,ry+3,st_w-4,13,10,st_fg,true,rtl,true,false);
                            constexpr int fr_w=82,gt_w=46;
                            const int sp_w=std::max(44,col_w-12-fr_w-gt_w-8);
                            const int sp_x=rtl ? (sc_col.cx+col_w-6-sp_w) : (sc_col.cx+6);
                            const int fr_x=rtl ? (sc_col.cx+6+gt_w+4) : (sp_x+sp_w+4);
                            const int gt_x=rtl ? (sc_col.cx+6) : (fr_x+fr_w+4);
                            cache.draw_label(renderer,r.special_tag,"Special",sp_x,ry+18,sp_w,13,10,gold,false,rtl,false,false);
                            if(r.stamina_tier!=ClassicStaminaTierKind::unavailable && !r.freshness_badge.empty()) {
                                const SDL_Color fr_bg=(r.stamina_tier==ClassicStaminaTierKind::fresh) ? SDL_Color{18,92,58,255}
                                    : (r.stamina_tier==ClassicStaminaTierKind::ready) ? SDL_Color{22,68,86,255}
                                    : (r.stamina_tier==ClassicStaminaTierKind::tired) ? SDL_Color{110,68,18,255} : SDL_Color{128,30,36,255};
                                const SDL_Color fr_bd=(r.stamina_tier==ClassicStaminaTierKind::fresh) ? SDL_Color{96,232,160,255}
                                    : (r.stamina_tier==ClassicStaminaTierKind::ready) ? SDL_Color{112,198,226,255}
                                    : (r.stamina_tier==ClassicStaminaTierKind::tired) ? gold : SDL_Color{240,108,108,255};
                                const SDL_Color fr_fg=(r.stamina_tier==ClassicStaminaTierKind::fresh) ? SDL_Color{196,255,222,255}
                                    : (r.stamina_tier==ClassicStaminaTierKind::ready) ? SDL_Color{204,240,252,255}
                                    : (r.stamina_tier==ClassicStaminaTierKind::tired) ? SDL_Color{255,232,152,255} : SDL_Color{255,204,204,255};
                                fill(renderer,fr_x,ry+18,fr_w,14,fr_bg);
                                outline(renderer,{fr_x,ry+18,fr_w,14},fr_bd);
                                cache.draw_label(renderer,r.freshness_badge,
                                                 fr_x+2,ry+18,fr_w-4,13,9,fr_fg,true,rtl,true,false);
                            }
                            cache.draw_label(renderer,r.guts_text,gt_x,ry+18,gt_w,13,10,
                                             is_tired ? SDL_Color{255,168,160,255} : SDL_Color{180,238,204,255},true,!rtl,false,false);
                            const int bar_x=sc_col.cx+6,bar_y=ry+rh-8,bar_w=col_w-12,bar_h=5;
                            fill(renderer,bar_x,bar_y,bar_w,bar_h,SDL_Color{12,26,38,255});
                            const int fw=(bar_w*static_cast<int>(r.stamina_pct))/100;
                            if(fw>0) {
                                const int fx=rtl ? (bar_x+bar_w-fw) : bar_x;
                                const SDL_Color bar_col=is_tired ? SDL_Color{224,78,78,255}
                                    : (r.stamina_pct>=50u ? SDL_Color{72,216,148,255} : gold);
                                fill(renderer,fx,bar_y,fw,bar_h,bar_col);
                            }
                            outline(renderer,{bar_x,bar_y,bar_w,bar_h},SDL_Color{68,108,128,255});
                        }
                    }
                    if(!subs.feedback_toast.empty()) {
                        const SDL_Color tbg=subs.feedback_is_error ? SDL_Color{78,24,28,255} : SDL_Color{20,76,54,255};
                        const SDL_Color tbd=subs.feedback_is_error ? SDL_Color{236,98,98,255} : SDL_Color{96,222,156,255};
                        const SDL_Color tfg=subs.feedback_is_error ? SDL_Color{255,210,210,255} : SDL_Color{204,255,220,255};
                        fill(renderer,bx+12,by+bh-25,bw-24,20,tbg);
                        outline(renderer,{bx+12,by+bh-25,bw-24,20},tbd);
                        cache.draw_label(renderer,subs.feedback_toast,"Sub Toast",bx+16,by+bh-24,bw-32,18,11,
                                         tfg,true,rtl,true,false);
                    } else {
                        constexpr int act_gap=6;
                        const int act_y=by+bh-25,act_h=20,act_w=(bw-24-act_gap*3)/4;
                        for(std::size_t col=0u;col<4u;++col) {
                            const auto& act=tdec.footer_actions[col];
                            const int ax=bx+12+static_cast<int>(col)*(act_w+act_gap);
                            const SDL_Color abg=act.primary ? SDL_Color{28,82,62,255} : SDL_Color{20,42,58,255};
                            const SDL_Color abd=act.primary ? gold : SDL_Color{76,112,132,255};
                            fill(renderer,ax,act_y,act_w,act_h,abg);
                            outline(renderer,{ax,act_y,act_w,act_h},abd);
                            if(act.primary)fill(renderer,rtl ? (ax+act_w-4) : (ax+1),act_y+2,3,act_h-4,SDL_Color{255,208,84,255});
                            constexpr int ktag_w=38;
                            const int kx=rtl ? (ax+4) : (ax+act_w-4-ktag_w);
                            fill(renderer,kx,act_y+3,ktag_w,act_h-6,SDL_Color{16,32,44,255});
                            outline(renderer,{kx,act_y+3,ktag_w,act_h-6},act.primary ? gold : SDL_Color{82,118,136,255});
                            cache.draw_label(renderer,act.key_tag,
                                             kx+1,act_y+3,ktag_w-2,act_h-6,9,act.primary ? gold : paper,true,rtl,true,false);
                            const int flx=rtl ? (kx+ktag_w+4) : (ax+7);
                            cache.draw_label(renderer,act.label,
                                             flx,act_y+2,act_w-ktag_w-13,act_h-4,10,act.primary ? gold : paper,act.primary,rtl,true,false);
                        }
                    }
                }
            }
        }
        {
            const bool in_halftime_now=match.flow.stage==ClassicMatchFlowStage::interval ||
                (session.phase>=FieldSessionPhase::observed_period_display &&
                 session.phase<=FieldSessionPhase::observed_interval_restart);
            const bool form_tactics=tactics_active(match) && match.tactics_ui.tab==ClassicTacticsTab::formation_defense && !in_halftime_now;
            if(!pbanner.active && !spb.active && !match.extras.preview_xp_card() && !match.extras.preview_match_stats() &&
               !match.extras.preview_subs() && (form_tactics || match.extras.preview_tactics())) {
                const auto tv=match.extras.build_tactics_formation_view(state,form_tactics,match.language);
                if(tv.active) {
                    const int bx=pitch.x+10,by=pitch.y+8,bw=pitch.w-20,bh=pitch.h-16;
                    fill(renderer,bx,by,bw,bh,ink);
                    outline(renderer,{bx,by,bw,bh},gold);
                    outline(renderer,{bx+2,by+2,bw-4,bh-4},SDL_Color{78,128,148,255});

                    constexpr int code_w=92;
                    const int hdr_x=rtl ? (bx+12+code_w+8) : (bx+12);
                    const int hdr_w=std::max(140,bw-24-code_w-8);
                    const int code_x=rtl ? (bx+12) : (bx+bw-12-code_w);
                    cache.draw_label(renderer,tv.title,"Tactical Formation",hdr_x,by+6,hdr_w,18,13,gold,true,rtl,false,false);
                    fill(renderer,code_x,by+5,code_w,18,SDL_Color{22,74,56,255});
                    outline(renderer,{code_x,by+5,code_w,18},gold);
                    cache.draw_label(renderer,tv.formation_code,code_x+3,by+6,code_w-6,16,11,
                                     SDL_Color{196,255,214,255},true,rtl,true,false);
                    fill(renderer,bx+10,by+27,bw-20,1,SDL_Color{72,104,124,255});

                    constexpr int gap=10;
                    const int body_y=by+34,body_h=bh-62;
                    const int p_w=(bw-24-gap)*56/100;
                    const int s_w=bw-24-gap-p_w;
                    const int p_x=rtl ? (bx+bw-12-p_w) : (bx+12);
                    const int s_x=rtl ? (bx+12) : (p_x+p_w+gap);

                    const int pitch_box_h=body_h-38;
                    fill(renderer,p_x,body_y,p_w,pitch_box_h,SDL_Color{22,78,50,255});
                    for(int st=0;st<8;st+=2) {
                        fill(renderer,p_x+(st*p_w)/8,body_y,p_w/8,pitch_box_h,SDL_Color{27,92,59,255});
                    }
                    outline(renderer,{p_x,body_y,p_w,pitch_box_h},paper);
                    fill(renderer,p_x+p_w/2,body_y+2,1,pitch_box_h-4,SDL_Color{190,224,204,255});
                    outline(renderer,{p_x+p_w/2-26,body_y+pitch_box_h/2-26,52,52},SDL_Color{190,224,204,255});
                    outline(renderer,{p_x+2,body_y+pitch_box_h/4,38,pitch_box_h/2},SDL_Color{190,224,204,255});
                    outline(renderer,{p_x+p_w-40,body_y+pitch_box_h/4,38,pitch_box_h/2},SDL_Color{190,224,204,255});
                    const auto kits=resolve_classic_active_team_kits(match.sprite_renderer,state);
                    const auto links=build_classic_tactics_formation_links(tv.markers);
                    for(const auto& lk:links) {
                        const int x0=p_x+14+static_cast<int>(tv.markers[lk.from_index].nx*static_cast<float>(p_w-28));
                        const int y0=body_y+14+static_cast<int>(tv.markers[lk.from_index].ny*static_cast<float>(pitch_box_h-28));
                        const int x1=p_x+14+static_cast<int>(tv.markers[lk.to_index].nx*static_cast<float>(p_w-28));
                        const int y1=body_y+14+static_cast<int>(tv.markers[lk.to_index].ny*static_cast<float>(pitch_box_h-28));
                        if(lk.spine_link)SDL_SetRenderDrawColor(renderer,214,204,132,255);
                        else SDL_SetRenderDrawColor(renderer,124,214,176,255);
                        SDL_RenderDrawLine(renderer,x0,y0,x1,y1);
                    }
                    for(const auto& mk:tv.markers) {
                        const int mx=p_x+14+static_cast<int>(mk.nx*static_cast<float>(p_w-28));
                        const int my=body_y+14+static_cast<int>(mk.ny*static_cast<float>(pitch_box_h-28));
                        const int r=mk.is_gk ? 10 : (mk.is_captain ? 10 : 9);
                        const ClassicRgbaColor kit_fill=mk.is_gk ? kits.home.keeper_jersey : kits.home.jersey_primary;
                        const ClassicRgbaColor kit_trim=mk.is_gk ? kits.home.keeper_accent : kits.home.jersey_secondary;
                        const SDL_Color txt_col=classic_rgba_is_light(kit_fill) ? ink : SDL_Color{255,255,255,255};
                        if(mk.is_captain)disc(renderer,mx,my,r+3,gold);
                        disc(renderer,mx,my,r+1,sdl_rgb(kit_trim));
                        disc(renderer,mx,my,r,sdl_rgb(kit_fill));
                        cache.draw_label(renderer,mk.shirt_label,mx-r,my-6,r*2,12,9,
                                         txt_col,true,rtl,true,false);
                    }
                    const int sw_x=rtl ? (p_x+5) : (p_x+p_w-31);
                    const int sw_y=body_y+4;
                    fill(renderer,sw_x,sw_y,10,10,sdl_rgb(kits.home.jersey_primary));
                    outline(renderer,{sw_x,sw_y,10,10},paper);
                    fill(renderer,sw_x+12,sw_y,10,10,sdl_rgb(kits.home.jersey_secondary));
                    outline(renderer,{sw_x+12,sw_y,10,10},paper);
                    fill(renderer,p_x,body_y+pitch_box_h+4,p_w,17,SDL_Color{18,46,60,255});
                    outline(renderer,{p_x,body_y+pitch_box_h+4,p_w,17},SDL_Color{88,164,148,255});
                    cache.draw_label(renderer,tv.attack_direction_label,"ATTACK DIRECTION",p_x+4,body_y+pitch_box_h+5,p_w-8,15,10,
                                     gold,true,rtl,true,false);
                    cache.draw_label(renderer,tv.pitch_caption,"Starting XI",p_x,body_y+pitch_box_h+23,p_w,14,10,
                                     SDL_Color{187,212,198,255},false,rtl,true,false);

                    fill(renderer,s_x,body_y,s_w,body_h,SDL_Color{18,40,54,255});
                    outline(renderer,{s_x,body_y,s_w,body_h},SDL_Color{78,128,148,255});
                    int sy=body_y+6;
                    cache.draw_label(renderer,tv.formation_heading,"Formation",s_x+8,sy,s_w-16,15,11,
                                     SDL_Color{168,218,236,255},true,rtl,false,false);
                    sy+=17;
                    const int fp_gap=4;
                    const int fp_w=(s_w-16-fp_gap*3)/4;
                    const unsigned active_pill=tv.formation<3u ? static_cast<unsigned>(tv.formation) : 3u;
                    for(std::size_t col=0u;col<4u;++col) {
                        const std::size_t idx=rtl ? (3u-col) : col;
                        const int fx=s_x+8+static_cast<int>(col)*(fp_gap+fp_w);
                        const bool sel=(idx==active_pill);
                        fill(renderer,fx,sy,fp_w,22,sel ? SDL_Color{26,86,62,255} : SDL_Color{22,48,66,255});
                        outline(renderer,{fx,sy,fp_w,22},sel ? gold : SDL_Color{78,118,138,255});
                        if(sel)fill(renderer,rtl ? (fx+fp_w-4) : (fx+1),sy+2,3,18,SDL_Color{255,208,84,255});
                        cache.draw_label(renderer,tv.formation_pills[idx],
                                         fx+2,sy+4,fp_w-4,14,10,sel ? gold : paper,true,rtl,true,false);
                    }
                    sy+=28;
                    const struct { std::wstring_view head; std::wstring_view val; SDL_Color bg; SDL_Color bd; SDL_Color fg; bool hi; } strat_boxes[3]{
                        {tv.stance_heading,tv.stance_label,
                         tv.defense_tactic==1u ? SDL_Color{92,34,38,255} : (tv.defense_tactic==2u ? SDL_Color{24,62,88,255} : SDL_Color{22,74,56,255}),
                         gold,gold,true},
                        {tv.wing_heading,tv.wing_label,SDL_Color{22,52,70,255},SDL_Color{96,172,196,255},paper,false},
                        {tv.offside_heading,tv.offside_label,
                         tv.offside_trap ? SDL_Color{22,82,56,255} : SDL_Color{44,56,66,255},
                         tv.offside_trap ? SDL_Color{96,214,152,255} : SDL_Color{112,132,144,255},
                         tv.offside_trap ? SDL_Color{196,255,214,255} : SDL_Color{190,204,212,255},false},
                    };
                    for(const auto& sb:strat_boxes) {
                        cache.draw_label(renderer,sb.head,"Strategy",s_x+8,sy,s_w-16,14,10,
                                         SDL_Color{168,218,236,255},true,rtl,false,false);
                        sy+=15;
                        fill(renderer,s_x+8,sy,s_w-16,23,sb.bg);
                        outline(renderer,{s_x+8,sy,s_w-16,23},sb.bd);
                        if(sb.hi)fill(renderer,rtl ? (s_x+s_w-12) : (s_x+9),sy+2,3,19,SDL_Color{255,208,84,255});
                        cache.draw_label(renderer,sb.val,"Value",s_x+12,sy+4,s_w-24,15,11,sb.fg,true,rtl,true,false);
                        sy+=29;
                    }
                    if(!tv.strategy_effect_hint.empty()) {
                        const SDL_Color ef_bg=tv.defense_tactic==1u ? SDL_Color{64,26,30,255}
                            : (tv.defense_tactic==2u ? SDL_Color{20,48,68,255} : SDL_Color{20,56,48,255});
                        const SDL_Color ef_bd=tv.defense_tactic==1u ? SDL_Color{240,124,112,255}
                            : (tv.defense_tactic==2u ? SDL_Color{112,192,236,255} : SDL_Color{96,214,152,255});
                        const SDL_Color ef_fg=tv.defense_tactic==1u ? SDL_Color{255,216,204,255}
                            : (tv.defense_tactic==2u ? SDL_Color{196,236,255,255} : SDL_Color{196,255,218,255});
                        fill(renderer,s_x+8,sy,s_w-16,24,ef_bg);
                        outline(renderer,{s_x+8,sy,s_w-16,24},ef_bd);
                        cache.draw_label(renderer,tv.strategy_effect_hint,
                                         s_x+12,sy+4,s_w-24,16,10,ef_fg,true,rtl,true,false);
                    }

                    draw_sdl_contextual_legend_strip(
                        renderer,cache,match.language,
                        bx+12,by+bh-25,bw-24,20,ClassicContextualLegendContext::tactics,false,
                        SDL_Color{28,82,62,255},SDL_Color{255,208,84,255},true);
                }
            }
        }
        {
            if(!pbanner.active && !spb.active && !match.extras.preview_xp_card() && !match.extras.preview_match_stats() &&
               !match.extras.preview_subs() && !match.extras.preview_tactics() && match.extras.preview_lineup()) {
                const auto lv=match.extras.build_match_lineup_scouting_view(
                    state,match.bench,match.flow,false,match.language,match.mod_manager.name_overrides(match.language));
                if(lv.active) {
                    const int bx=pitch.x+8,by=pitch.y+6,bw=pitch.w-16,bh=pitch.h-12;
                    fill(renderer,bx,by,bw,bh,ink);
                    outline(renderer,{bx,by,bw,bh},gold);
                    outline(renderer,{bx+2,by+2,bw-4,bh-4},SDL_Color{78,128,148,255});

                    constexpr int pill_w=244;
                    const int hdr_x=rtl ? (bx+10+pill_w+6) : (bx+10);
                    const int hdr_w=std::max(140,bw-20-pill_w-6);
                    const int pill_x=rtl ? (bx+10) : (bx+bw-10-pill_w);
                    cache.draw_label(renderer,lv.title,"Starting XI",hdr_x,by+5,hdr_w,17,12,gold,true,rtl,false,false);
                    fill(renderer,pill_x,by+4,pill_w,17,SDL_Color{22,74,56,255});
                    outline(renderer,{pill_x,by+4,pill_w,17},gold);
                    cache.draw_label(renderer,lv.stage_diff_pill,"Stage Pill",pill_x+3,by+5,pill_w-6,15,10,
                                     SDL_Color{196,255,214,255},true,rtl,true,false);

                    const int ace_y=by+24,ace_h=38;
                    fill(renderer,bx+10,ace_y,bw-20,ace_h,SDL_Color{22,46,64,255});
                    outline(renderer,{bx+10,ace_y,bw-20,ace_h},SDL_Color{96,174,196,255});
                    constexpr int p_sz=32;
                    const int lp_x=bx+13,rp_x=bx+bw-13-p_sz;
                    const auto* spr=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
                    const auto& left_p=rtl ? lv.rival_ace_portrait : lv.home_captain_portrait;
                    const auto& right_p=rtl ? lv.home_captain_portrait : lv.rival_ace_portrait;
                    cache.draw_portrait_surface(renderer,4u,match.story.render_portrait_surface(left_p,ClassicPixelFormat::bgra8888,2,spr),lp_x,ace_y+3,p_sz);
                    cache.draw_portrait_surface(renderer,5u,match.story.render_portrait_surface(right_p,ClassicPixelFormat::bgra8888,2,spr),rp_x,ace_y+3,p_sz);

                    const int mid_x=lp_x+p_sz+8,mid_w=std::max(140,rp_x-mid_x-8);
                    const int half_mw=(mid_w-6)/2;
                    const int mc1=rtl ? (mid_x+half_mw+6) : mid_x;
                    const int mc2=rtl ? mid_x : (mid_x+half_mw+6);
                    cache.draw_label(renderer,lv.ace_callout_title,"Rival Ace",mc1,ace_y+3,half_mw,14,10,
                                     SDL_Color{255,198,136,255},true,rtl,false,false);
                    cache.draw_label(renderer,lv.ace_player_line,"Ace Player",mc2,ace_y+3,half_mw,14,10,paper,true,rtl,false,false);
                    cache.draw_label(renderer,lv.ace_special_shot,"Special Shot",mc1,ace_y+19,half_mw,14,10,gold,true,rtl,false,false);
                    cache.draw_label(renderer,lv.starting_vs_bench_line,"Bench Ready",mc2,ace_y+19,half_mw,14,10,
                                     SDL_Color{168,236,196,255},false,rtl,false,false);

                    const int col_w=(bw-28)/2;
                    const int lx=bx+10,rx=bx+bw-10-col_w;
                    const int col_y=by+65;
                    cache.draw_label(renderer,lv.display_left_header,"Left XI",lx,col_y,col_w,15,11,
                                     rtl ? SDL_Color{255,168,156,255} : SDL_Color{142,218,255,255},true,rtl,true,false);
                    cache.draw_label(renderer,lv.display_right_header,"Right XI",rx,col_y,col_w,15,11,
                                     rtl ? SDL_Color{142,218,255,255} : SDL_Color{255,168,156,255},true,rtl,true,false);
                    fill(renderer,bx+10,col_y+16,bw-20,1,SDL_Color{72,104,124,255});

                    const int list_top=col_y+19;
                    const int row_stride=std::max(18,(bh-106)/11);
                    const int rh=std::max(16,row_stride-2);
                    const struct { const std::vector<ClassicLineupScoutRow>& rows; int cx; } xi_cols[2]{
                        {lv.display_left_xi,lx}, {lv.display_right_xi,rx},
                    };
                    for(const auto& xc:xi_cols) {
                        for(std::size_t idx=0u;idx<xc.rows.size() && idx<11u;++idx) {
                            const auto& r=xc.rows[idx];
                            const int ry=list_top+static_cast<int>(idx)*row_stride;
                            const bool hi=(r.is_captain || r.is_rival_ace);
                            const SDL_Color bg=r.is_captain ? SDL_Color{28,64,54,255}
                                : (r.is_rival_ace ? SDL_Color{66,28,36,255} : SDL_Color{16,38,52,255});
                            const SDL_Color bd=r.is_captain ? gold
                                : (r.is_rival_ace ? SDL_Color{240,118,112,255} : SDL_Color{52,88,108,255});
                            fill(renderer,xc.cx,ry,col_w,rh,bg);
                            outline(renderer,{xc.cx,ry,col_w,rh},bd);
                            constexpr int pos_w=40,num_w=24,tag_w=72;
                            const int pos_x=rtl ? (xc.cx+col_w-3-pos_w) : (xc.cx+3);
                            const int num_x=rtl ? (pos_x-2-num_w) : (pos_x+pos_w+2);
                            const int tag_x=rtl ? (xc.cx+3) : (xc.cx+col_w-3-tag_w);
                            const int nm_x=rtl ? (tag_x+tag_w+3) : (num_x+num_w+3);
                            const int nm_w=std::max(40,col_w-6-pos_w-num_w-tag_w-8);
                            const SDL_Color pos_bg=r.is_gk ? SDL_Color{36,118,96,255}
                                : (hi ? SDL_Color{116,74,24,255} : SDL_Color{36,78,124,255});
                            fill(renderer,pos_x,ry+2,pos_w,rh-4,pos_bg);
                            cache.draw_label(renderer,r.pos_tag,pos_x+1,ry+2,pos_w-2,rh-4,9,paper,true,rtl,true,false);
                            cache.draw_label(renderer,r.shirt_num,num_x,ry+2,num_w,rh-4,10,gold,true,rtl,true,false);
                            cache.draw_label(renderer,r.player_label,"Player",nm_x,ry+2,nm_w,rh-4,10,paper,hi,rtl,false,false);
                            cache.draw_label(renderer,r.role_or_move,tag_x,ry+2,tag_w,rh-4,10,
                                             r.is_captain ? gold : (r.is_rival_ace ? SDL_Color{255,184,176,255} : SDL_Color{176,214,226,255}),
                                             hi,rtl,true,false);
                        }
                    }

                    cache.draw_label(renderer,lv.controls_hint,"Kickoff/Tactics",bx+10,by+bh-17,bw-20,14,10,
                                     SDL_Color{187,212,198,255},false,rtl,true,false);
                }
            }
        }
        {
            if(!duel.active && !pbanner.active && !spb.active && !match.extras.preview_xp_card() &&
               !match.extras.preview_match_stats() && !match.extras.preview_subs() &&
               !match.extras.preview_tactics() && !match.extras.preview_lineup()) {
                const auto amv=match.extras.build_action_menu_card_view(
                    state,match.content,match.language,match.mod_manager.name_overrides(match.language));
                if(amv.active) {
                    const int bx=pitch.x+8,by=pitch.y+6,bw=pitch.w-16,bh=pitch.h-12;
                    fill(renderer,bx,by,bw,bh,ink);
                    outline(renderer,{bx,by,bw,bh},gold);
                    outline(renderer,{bx+2,by+2,bw-4,bh-4},SDL_Color{78,128,148,255});

                    constexpr int st_pill_w=112,zone_pill_w=126;
                    const int pill_x=rtl ? (bx+10) : (bx+bw-10-st_pill_w);
                    const int zone_x=rtl ? (pill_x+st_pill_w+5) : (pill_x-5-zone_pill_w);
                    const int hdr_x=rtl ? (zone_x+zone_pill_w+6) : (bx+10);
                    const int hdr_w=std::max(110,bw-20-st_pill_w-zone_pill_w-11);
                    cache.draw_label(renderer,amv.title,"Action Menu",hdr_x,by+4,hdr_w,18,12,gold,true,rtl,false,false);
                    const auto ctx_sb=build_classic_action_sidebar_card_view(
                        state,match.content,match.language,true,false);
                    fill(renderer,zone_x,by+4,zone_pill_w,18,SDL_Color{18,48,68,255});
                    outline(renderer,{zone_x,by+4,zone_pill_w,18},SDL_Color{96,178,224,255});
                    cache.draw_label(renderer,ctx_sb.pitch_context_pill,
                                     zone_x+3,by+5,zone_pill_w-6,15,9,SDL_Color{154,224,252,255},true,rtl,true,false);
                    const SDL_Color st_bg=amv.selected_affordable ? SDL_Color{22,82,56,255} : SDL_Color{104,28,34,255};
                    const SDL_Color st_bd=amv.selected_affordable ? SDL_Color{96,224,152,255} : SDL_Color{240,108,104,255};
                    const SDL_Color st_fg=amv.selected_affordable ? SDL_Color{196,255,214,255} : SDL_Color{255,198,196,255};
                    fill(renderer,pill_x,by+4,st_pill_w,18,st_bg);
                    outline(renderer,{pill_x,by+4,st_pill_w,18},st_bd);
                    cache.draw_label(renderer,amv.guts_status_badge,
                                     pill_x+3,by+5,st_pill_w-6,15,10,st_fg,true,rtl,true,false);
                    fill(renderer,bx+10,by+24,bw-20,1,SDL_Color{62,102,122,255});

                    // Carrier vs Defender Clash Strip
                    const int clash_y=by+27,clash_h=56;
                    const int side_w=(bw-24)/2;
                    const int lx=bx+10,rx=bx+bw-10-side_w;
                    draw_sdl_clash_actor_box(renderer,cache,match,rtl,lx,clash_y,side_w,clash_h,
                                             amv.display_left_is_carrier,true,4u,
                                             amv.display_left_badge,nullptr,amv.display_left_name,
                                             amv.display_left_lv_guts,amv.display_left_portrait);
                    draw_sdl_clash_actor_box(renderer,cache,match,rtl,rx,clash_y,side_w,clash_h,
                                             !amv.display_left_is_carrier,false,5u,
                                             amv.display_right_badge,nullptr,amv.display_right_name,
                                             amv.display_right_lv_guts,amv.display_right_portrait);

                    // Action Power vs Defense Pressure Dual-Fill Comparison Bar
                    const int pwr_y=by+86;
                    cache.draw_label(renderer,amv.power_ratio_label,"Power Clash",
                                     bx+12,pwr_y,bw-24,15,10,gold,true,rtl,true,false);
                    const int pbar_x=bx+12,pbar_y=pwr_y+17,pbar_w=bw-24,pbar_h=13;
                    const int left_fill=std::clamp((pbar_w*static_cast<int>(amv.left_power_pct))/100,10,pbar_w-10);
                    const SDL_Color car_bar{66,174,244,255},def_bar{224,96,92,255};
                    fill(renderer,pbar_x,pbar_y,left_fill,pbar_h,amv.display_left_is_carrier ? car_bar : def_bar);
                    fill(renderer,pbar_x+left_fill,pbar_y,pbar_w-left_fill,pbar_h,amv.display_left_is_carrier ? def_bar : car_bar);
                    outline(renderer,{pbar_x,pbar_y,pbar_w,pbar_h},SDL_Color{178,208,224,255});
                    fill(renderer,pbar_x+left_fill-1,pbar_y-1,2,pbar_h+2,paper);

                    // 5 Action Options
                    const int opt_hdr_y=by+121;
                    cache.draw_label(renderer,amv.options_header,"Action Commands",
                                     bx+12,opt_hdr_y,bw-24,14,10,SDL_Color{168,224,240,255},true,rtl,false,false);
                    const int row_top=opt_hdr_y+16;
                    constexpr int row_stride=25,rh=22;
                    for(std::size_t idx=0u;idx<amv.options.size() && idx<5u;++idx) {
                        const auto& r=amv.options[idx];
                        const int ry=row_top+static_cast<int>(idx)*row_stride;
                        const SDL_Color rbg=r.selected
                            ? (r.affordable ? SDL_Color{28,68,58,255} : SDL_Color{86,28,34,255})
                            : (r.is_special ? (r.affordable ? SDL_Color{46,24,34,255} : SDL_Color{48,22,28,255})
                                            : (r.affordable ? SDL_Color{16,38,52,255} : SDL_Color{44,24,30,255}));
                        const SDL_Color rbd=r.selected ? gold
                            : (r.is_special ? SDL_Color{214,132,92,255}
                                            : (r.affordable ? SDL_Color{58,98,118,255} : SDL_Color{154,68,72,255}));
                        fill(renderer,bx+12,ry,bw-24,rh,rbg);
                        outline(renderer,{bx+12,ry,bw-24,rh},rbd);
                        if(r.selected || r.is_special) {
                            const int acc_x=rtl ? (bx+bw-15) : (bx+12);
                            const SDL_Color acc_col=r.selected
                                ? (r.affordable ? gold : SDL_Color{240,108,104,255})
                                : SDL_Color{222,126,72,255};
                            fill(renderer,acc_x,ry+1,3,rh-2,acc_col);
                        }

                        constexpr int pw_w=78,cost_w=92,bdg_w=82;
                        const int row_x=bx+17,row_w=bw-34;
                        const int lbl_x=rtl ? (row_x+bdg_w+cost_w+pw_w+10) : row_x;
                        const int pw_x=rtl ? (row_x+bdg_w+cost_w+6) : (row_x+row_w-bdg_w-cost_w-pw_w-6);
                        const int cost_x=rtl ? (row_x+bdg_w+3) : (row_x+row_w-bdg_w-cost_w-3);
                        const int bdg_x=rtl ? row_x : (row_x+row_w-bdg_w);
                        const int lbl_w=std::max(100,row_w-pw_w-cost_w-bdg_w-12);
                        const std::wstring prefix=r.selected ? L"\u25B6 " : L"  ";
                        cache.draw_label(renderer,prefix+r.label,ascii_text(r.label),
                                         lbl_x,ry+3,lbl_w,rh-6,10,r.selected ? gold : paper,r.selected,rtl,false,false);
                        cache.draw_label(renderer,r.power_label,
                                         pw_x,ry+4,pw_w,rh-8,9,SDL_Color{154,218,248,255},r.selected,rtl,true,false);
                        fill(renderer,cost_x,ry+2,cost_w,rh-4,SDL_Color{20,42,58,255});
                        outline(renderer,{cost_x,ry+2,cost_w,rh-4},
                                r.guts_cost>0u ? SDL_Color{96,158,186,255} : SDL_Color{72,148,118,255});
                        cache.draw_label(renderer,r.cost_label,
                                         cost_x+2,ry+4,cost_w-4,rh-8,9,SDL_Color{224,230,210,255},false,rtl,true,false);
                        const SDL_Color obg=r.affordable ? SDL_Color{22,74,52,255} : SDL_Color{96,28,34,255};
                        const SDL_Color ofg=r.affordable ? SDL_Color{182,250,204,255} : SDL_Color{255,192,192,255};
                        fill(renderer,bdg_x,ry+2,bdg_w,rh-4,obg);
                        outline(renderer,{bdg_x,ry+2,bdg_w,rh-4},
                                r.affordable ? SDL_Color{84,196,136,255} : SDL_Color{224,96,96,255});
                        cache.draw_label(renderer,r.status_badge,
                                         bdg_x+2,ry+4,bdg_w-4,rh-8,9,ofg,true,rtl,true,false);
                    }

                    // Guts Cost vs Remaining Guts Meter
                    const int gm_y=by+267;
                    cache.draw_label(renderer,amv.guts_meter_label,"Guts Meter",
                                     bx+12,gm_y,bw-24,15,10,paper,true,rtl,false,false);
                    const int gbar_x=bx+12,gbar_y=gm_y+18,gbar_w=bw-24,gbar_h=13;
                    fill(renderer,gbar_x,gbar_y,gbar_w,gbar_h,SDL_Color{14,28,38,255});
                    const int gfill=std::clamp((gbar_w*static_cast<int>(amv.remaining_guts_pct))/100,0,gbar_w);
                    if(gfill>0) {
                        const int gfx=rtl ? (gbar_x+gbar_w-gfill) : gbar_x;
                        fill(renderer,gfx,gbar_y,gfill,gbar_h,
                             amv.selected_affordable ? SDL_Color{72,212,138,255} : SDL_Color{222,92,92,255});
                    }
                    outline(renderer,{gbar_x,gbar_y,gbar_w,gbar_h},SDL_Color{128,168,188,255});
                    if(gfill>0 && gfill<gbar_w) {
                        const int mk_x=rtl ? (gbar_x+gbar_w-gfill-1) : (gbar_x+gfill-1);
                        fill(renderer,mk_x,gbar_y-1,2,gbar_h+2,paper);
                    }

                    cache.draw_label(renderer,amv.controls_hint,"Up/Down Select",
                                     bx+10,by+bh-18,bw-20,14,10,SDL_Color{187,212,198,255},false,rtl,true,false);
                }
            }
        }
        {
            const bool pk_suppressed_by_modal=
                match.extras.settings_card().active() || match.extras.keybind_help().active() ||
                match.extras.stats_drawer().active() || match.extras.save_browser().active() ||
                match.extras.replay_theater().active() || match.extras.mod_browser().active() ||
                match.preview_pause_menu ||
                (paused && (match.extras.focus_loss_paused() || !match.extras.render_check_active()));
            ClassicPenaltyScoreboardDecorInput ps_in{};
            ps_in.active=pk_card.active;
            ps_in.suppressed_by_modal=pk_suppressed_by_modal;
            ps_in.suppress_on_original_render_check=
                match.extras.render_check_active() &&
                match.extras.difficulty().id==agy::DifficultyProfileId::original &&
                !match.preview_penalty_scoreboard && !match.extras.preview_pk_shootout();
            ps_in.sudden_death=pk_card.sudden_death;
            ps_in.home_kicking=pk_card.home_kicking;
            ps_in.stage0=match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0};
            ps_in.round_number=pk_card.round_number;
            ps_in.home_scored=pk_card.home_scored;
            ps_in.away_scored=pk_card.away_scored;
            for(std::size_t i=0u;i<5u;++i) {
                const auto hp=pk_card.home_pips_logical[i];
                const auto ap=pk_card.away_pips_logical[i];
                ps_in.home_pips_logical[i]=(hp==ClassicPkPipKind::scored ? ClassicPkTallyState::scored : (hp==ClassicPkPipKind::missed ? ClassicPkTallyState::missed : ClassicPkTallyState::pending));
                ps_in.away_pips_logical[i]=(ap==ClassicPkPipKind::scored ? ClassicPkTallyState::scored : (ap==ClassicPkPipKind::missed ? ClassicPkTallyState::missed : ClassicPkTallyState::pending));
            }
            ps_in.kicker_stamina=field.roster[pk_card.kicker_slot<22u ? pk_card.kicker_slot : 10u].stamina;
            ps_in.kicker_accuracy_pct=pk_card.accuracy_pct;
            ps_in.keeper_stamina=field.roster[pk_card.keeper_slot<22u ? pk_card.keeper_slot : 11u].stamina;
            ps_in.keeper_read_pct=pk_card.keeper_read_pct;
            ps_in.sprite_pack=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
            ps_in.language=match.language;
            const auto ps_decor=build_classic_penalty_scoreboard_decor_view(ps_in);
            if(!duel.active && !match.extras.preview_period_banner() && !match.extras.preview_set_piece() && !spb.active &&
               !match.extras.preview_xp_card() && !match.extras.preview_match_stats() &&
               !match.extras.preview_subs() && !match.extras.preview_tactics() &&
               !match.extras.preview_lineup() && !match.extras.preview_action_menu() && ps_decor.active) {
                const int bx=pitch.x+8,by=pitch.y+6,bw=pitch.w-16,bh=pitch.h-12;
                fill(renderer,bx,by,bw,bh,ink);
                outline(renderer,{bx,by,bw,bh},pk_card.sudden_death ? SDL_Color{246,118,108,255} : gold);
                outline(renderer,{bx+2,by+2,bw-4,bh-4},SDL_Color{78,128,148,255});
                fill(renderer,ps_decor.active_edge_on_right ? (bx+bw-4) : (bx+1),by+3,3,bh-6,
                     pk_card.sudden_death ? SDL_Color{246,118,108,255} : gold);

                const auto pk_decor=build_classic_pk_shootout_decor_view(
                    true,pk_card.sudden_death,pk_card.round_number,
                    pk_card.selected_direction,pk_card.home_kicking,match.language);
                constexpr int rnd_w=120,mode_w=46;
                const int rnd_x=rtl ? (bx+10) : (bx+bw-10-rnd_w);
                const int mode_x=rtl ? (rnd_x+rnd_w+5) : (rnd_x-5-mode_w);
                const int hdr_x=rtl ? (mode_x+mode_w+6) : (bx+10);
                const int hdr_w=std::max(120,bw-20-rnd_w-mode_w-11);
                cache.draw_label(renderer,ps_decor.header_title,
                                 hdr_x,by+4,hdr_w,18,12,gold,true,rtl,false,false);
                const SDL_Color mbg=pk_card.sudden_death ? SDL_Color{124,32,40,255} : SDL_Color{20,76,58,255};
                const SDL_Color mbd=pk_card.sudden_death ? SDL_Color{246,118,108,255} : gold;
                fill(renderer,mode_x,by+4,mode_w,18,mbg);
                outline(renderer,{mode_x,by+4,mode_w,18},mbd);
                cache.draw_label(renderer,pk_decor.mode_chip,pk_card.sudden_death ? "PKSD" : "PK5",
                                 mode_x+2,by+5,mode_w-4,15,10,gold,true,rtl,true,false);
                const SDL_Color rbg=pk_card.sudden_death ? SDL_Color{108,28,36,255} : SDL_Color{22,74,56,255};
                const SDL_Color rbd=pk_card.sudden_death ? SDL_Color{246,118,108,255} : gold;
                fill(renderer,rnd_x,by+4,rnd_w,18,rbg);
                outline(renderer,{rnd_x,by+4,rnd_w,18},rbd);
                cache.draw_label(renderer,pk_card.round_badge,
                                 rnd_x+3,by+5,rnd_w-6,15,10,paper,true,rtl,true,false);
                fill(renderer,bx+10,by+24,bw-20,1,SDL_Color{62,102,122,255});

                // 5-Pip Scorecard Bar + Mirrored Team Kit Swatches
                const int pk_y=by+28,pk_h=30;
                fill(renderer,bx+10,pk_y,bw-20,pk_h,SDL_Color{16,38,52,255});
                outline(renderer,{bx+10,pk_y,bw-20,pk_h},SDL_Color{68,112,136,255});
                constexpr int score_w=88,tag_w=42,pip_s=20,pip_gap=3;
                const int score_x=bx+(bw-score_w)/2;
                fill(renderer,score_x,pk_y+3,score_w,24,SDL_Color{28,58,76,255});
                outline(renderer,{score_x,pk_y+3,score_w,24},gold);
                cache.draw_label(renderer,ps_decor.running_score_badge,
                                 score_x+3,pk_y+6,score_w-6,18,11,gold,true,rtl,true,false);

                draw_sdl_kit_chip(renderer,bx+14,pk_y+9,8,4,12,ps_decor.display_left_kit,paper);
                const int l_tag_x=bx+29;
                const int l_pips_x=l_tag_x+tag_w+4;
                cache.draw_label(renderer,pk_card.left_team_tag,"HOME",l_tag_x,pk_y+7,tag_w,16,10,
                                 rtl ? SDL_Color{255,168,156,255} : SDL_Color{142,218,255,255},true,rtl,true,false);
                for(std::size_t i=0u;i<5u;++i) {
                    draw_sdl_pk_pip(renderer,cache,&ps_decor,l_pips_x+static_cast<int>(i)*(pip_s+pip_gap),pk_y+5,pip_s,
                                    ps_decor.display_left_pips[i],i==ps_decor.active_pip_index);
                }
                draw_sdl_kit_chip(renderer,bx+bw-26,pk_y+9,8,4,12,ps_decor.display_right_kit,paper);
                const int r_tag_x=bx+bw-29-tag_w;
                const int r_pips_x=r_tag_x-4-(5*pip_s+4*pip_gap);
                cache.draw_label(renderer,pk_card.right_team_tag,"AWAY",r_tag_x,pk_y+7,tag_w,16,10,
                                 rtl ? SDL_Color{142,218,255,255} : SDL_Color{255,168,156,255},true,rtl,true,false);
                for(std::size_t i=0u;i<5u;++i) {
                    draw_sdl_pk_pip(renderer,cache,&ps_decor,r_pips_x+static_cast<int>(i)*(pip_s+pip_gap),pk_y+5,pip_s,
                                    ps_decor.display_right_pips[i],i==ps_decor.active_pip_index);
                }

                // Kicker vs Rival Keeper Clash Boxes
                const int clash_y=by+62,clash_h=58;
                const int side_w=(bw-24)/2;
                const int lx=bx+10,rx=bx+bw-10-side_w;
                draw_sdl_clash_actor_box(renderer,cache,match,rtl,lx,clash_y,side_w,clash_h,
                                         pk_card.display_left_is_kicker,true,4u,
                                         pk_card.display_left_badge,
                                         pk_card.display_left_is_kicker ? &pk_decor.shooter_stance_badge : &pk_decor.keeper_stance_badge,
                                         pk_card.display_left_name,pk_card.display_left_stats,pk_card.display_left_portrait);
                draw_sdl_clash_actor_box(renderer,cache,match,rtl,rx,clash_y,side_w,clash_h,
                                         !pk_card.display_left_is_kicker,false,5u,
                                         pk_card.display_right_badge,
                                         !pk_card.display_left_is_kicker ? &pk_decor.shooter_stance_badge : &pk_decor.keeper_stance_badge,
                                         pk_card.display_right_name,pk_card.display_right_stats,pk_card.display_right_portrait);

                // Turn Banner + Sudden-Death Indicator Strip
                {
                    const int turn_y=by+123,turn_h=19;
                    constexpr int sd_w=172,gap_t=8;
                    const int sd_x=rtl ? (bx+12) : (bx+bw-12-sd_w);
                    const int tb_x=rtl ? (sd_x+sd_w+gap_t) : (bx+12);
                    const int tb_w=std::max(140,bw-24-sd_w-gap_t);
                    const SDL_Color tbg=pk_card.home_kicking ? SDL_Color{18,58,84,255} : SDL_Color{76,34,42,255};
                    const SDL_Color tbd=pk_card.home_kicking ? SDL_Color{96,196,246,255} : SDL_Color{246,162,96,255};
                    fill(renderer,tb_x,turn_y,tb_w,turn_h,tbg);
                    outline(renderer,{tb_x,turn_y,tb_w,turn_h},tbd);
                    cache.draw_label(renderer,pk_card.turn_banner,pk_card.home_kicking ? "YOUR TURN: KICKER" : "YOUR TURN: KEEPER",
                                     tb_x+6,turn_y+2,tb_w-12,turn_h-4,10,gold,true,rtl,true,false);
                    const SDL_Color sbg=pk_card.sudden_death ? SDL_Color{124,28,36,255} : SDL_Color{18,52,66,255};
                    const SDL_Color sbd=pk_card.sudden_death ? SDL_Color{246,118,108,255} : SDL_Color{84,148,172,255};
                    fill(renderer,sd_x,turn_y,sd_w,turn_h,sbg);
                    outline(renderer,{sd_x,turn_y,sd_w,turn_h},sbd);
                    cache.draw_label(renderer,pk_card.sudden_death_badge,pk_card.sudden_death ? "SUDDEN DEATH" : "5-KICK SERIES",
                                     sd_x+4,turn_y+2,sd_w-8,turn_h-4,9,pk_card.sudden_death ? gold : paper,true,rtl,true,false);
                }

                // 3-Column Shot / Dive Direction Selector
                const int dir_hdr_y=by+145;
                cache.draw_label(renderer,pk_card.direction_heading,"Aim Direction",
                                 bx+12,dir_hdr_y,bw-24,15,10,gold,true,rtl,true,false);
                const int dir_y=by+162,dir_h=45,dir_gap=8;
                const int btn_w=(bw-24-2*dir_gap)/3;
                for(std::size_t idx=0u;idx<3u;++idx) {
                    const bool sel=(idx==pk_card.selected_direction);
                    const int dx=bx+12+static_cast<int>(idx)*(btn_w+dir_gap);
                    fill(renderer,dx,dir_y,btn_w,dir_h,sel ? SDL_Color{26,74,58,255} : SDL_Color{16,38,52,255});
                    outline(renderer,{dx,dir_y,btn_w,dir_h},sel ? gold : SDL_Color{62,102,122,255});
                    const SDL_Color gcol=sel ? gold : SDL_Color{84,128,150,255};
                    if(idx==0u) {
                        fill(renderer,dx+5,dir_y+5,14,2,gcol);
                        fill(renderer,dx+5,dir_y+5,2,8,gcol);
                    } else if(idx==1u) {
                        fill(renderer,dx+btn_w/2-9,dir_y+5,18,2,gcol);
                    } else {
                        fill(renderer,dx+btn_w-19,dir_y+5,14,2,gcol);
                        fill(renderer,dx+btn_w-7,dir_y+5,2,8,gcol);
                    }
                    const std::wstring lbl=(sel ? L"\u25B6 " : L"") + pk_card.direction_labels[idx];
                    cache.draw_label(renderer,lbl,ascii_text(pk_card.direction_labels[idx]),
                                     dx+6,dir_y+12,btn_w-12,22,13,sel ? gold : paper,true,rtl,true,false);
                }

                // Pressure, Stamina/Tech Pills & Accuracy Box
                const int hint_y=by+bh-23;
                const int pr_y=by+213;
                const int pr_h=std::max(98,hint_y-pr_y-10);
                const int pr_pad=std::max(0,(pr_h-98)/2);
                fill(renderer,bx+12,pr_y,bw-24,pr_h,SDL_Color{16,36,50,255});
                outline(renderer,{bx+12,pr_y,bw-24,pr_h},SDL_Color{68,112,136,255});
                cache.draw_label(renderer,pk_card.pressure_banner,"Accuracy Pressure",
                                 bx+18,pr_y+5+pr_pad,bw-36,15,10,paper,true,rtl,true,false);
                const int bar_x=bx+24,bar_y=pr_y+24+pr_pad,bar_w=bw-48,bar_h=11;
                const unsigned left_v=rtl ? pk_card.keeper_read_pct : pk_card.accuracy_pct;
                const unsigned tot_v=std::max<unsigned>(1u,unsigned(pk_card.accuracy_pct)+unsigned(pk_card.keeper_read_pct));
                const int left_fill=std::clamp(static_cast<int>((unsigned(bar_w)*left_v)/tot_v),16,bar_w-16);
                const SDL_Color kick_c{72,208,144,255},keep_c{224,96,92,255};
                fill(renderer,bar_x,bar_y,left_fill,bar_h,rtl ? keep_c : kick_c);
                fill(renderer,bar_x+left_fill,bar_y,bar_w-left_fill,bar_h,rtl ? kick_c : keep_c);
                outline(renderer,{bar_x,bar_y,bar_w,bar_h},SDL_Color{178,208,224,255});
                fill(renderer,bar_x+left_fill-1,bar_y-1,2,bar_h+2,paper);
                const int st_y=pr_y+41+pr_pad,st_h=22,st_gap=8;
                const int st_w=(bw-44-st_gap)/2;
                const int st_lx=bx+22,st_rx=st_lx+st_w+st_gap;
                const int kick_px=rtl ? st_rx : st_lx;
                const int keep_px=rtl ? st_lx : st_rx;
                fill(renderer,kick_px,st_y,st_w,st_h,SDL_Color{18,52,72,255});
                outline(renderer,{kick_px,st_y,st_w,st_h},SDL_Color{96,196,246,255});
                cache.draw_label(renderer,ps_decor.kicker_stamina_tech_pill,
                                 kick_px+4,st_y+3,st_w-8,15,9,SDL_Color{164,230,255,255},true,rtl,true,false);
                fill(renderer,keep_px,st_y,st_w,st_h,SDL_Color{62,26,34,255});
                outline(renderer,{keep_px,st_y,st_w,st_h},SDL_Color{236,118,112,255});
                cache.draw_label(renderer,ps_decor.keeper_stamina_tech_pill,
                                 keep_px+4,st_y+3,st_w-8,15,9,SDL_Color{255,188,182,255},true,rtl,true,false);
                cache.draw_label(renderer,pk_decor.aim_zone_summary,"Target Zone",
                                 bx+18,pr_y+71+pr_pad,bw-36,16,10,gold,true,rtl,true,false);

                draw_sdl_contextual_legend_strip(
                    renderer,cache,match.language,
                    bx+12,hint_y-1,bw-24,19,ClassicContextualLegendContext::pk_hud,false,
                    SDL_Color{20,56,46,255},gold,true);
            }
        }
        {
            if(!duel.active && !match.extras.preview_period_banner() && !match.extras.preview_set_piece() && !spb.active &&
               !match.extras.preview_xp_card() && !match.extras.preview_match_stats() &&
               !match.extras.preview_subs() && !match.extras.preview_tactics() &&
               !match.extras.preview_lineup() && !match.extras.preview_action_menu() &&
               !match.extras.preview_pk_shootout() && match.extras.preview_story_cutscene()) {
                const auto sc=match.extras.build_story_cutscene_view(
                    state,match.story,match.flow,match.language,match.mod_manager.name_overrides(match.language));
                if(sc.active) {
                    const auto sdec=build_classic_story_intermission_decor_view(
                        sc.stage_zero_based,match.sprite_renderer,sc.speaker_on_display_left,match.language);
                    const int bx=pitch.x+8,by=pitch.y+6,bw=pitch.w-16,bh=pitch.h-12;
                    // Opaque dark stage mat eliminates background GK/ball bleed across panel seams.
                    fill(renderer,bx,by,bw,bh,SDL_Color{10,22,34,255});

                    // Top Atmospheric Vignette Stage Card
                    const int top_h=156;
                    fill(renderer,bx,by,bw,top_h,SDL_Color{14,30,52,255});
                    fill(renderer,bx,by+100,bw,top_h-100,SDL_Color{20,58,44,255});
                    fill(renderer,bx+6,by+100,bw-12,2,SDL_Color{96,158,132,255});
                    outline(renderer,{bx,by,bw,top_h},gold);
                    outline(renderer,{bx+2,by+2,bw-4,top_h-4},SDL_Color{78,128,148,255});

                    constexpr int ch_w=174;
                    const int hdr_x=rtl ? (bx+10+ch_w+6) : (bx+10);
                    const int hdr_w=std::max(140,bw-20-ch_w-6);
                    const int ch_x=rtl ? (bx+10) : (bx+bw-10-ch_w);
                    cache.draw_label(renderer,sc.title,"Story Cutscene",hdr_x,by+5,hdr_w,18,12,gold,true,rtl,false,false);
                    fill(renderer,ch_x,by+4,ch_w,18,SDL_Color{22,70,58,255});
                    outline(renderer,{ch_x,by+4,ch_w,18},gold);
                    cache.draw_label(renderer,sc.stage_chapter_pill,
                                     ch_x+3,by+6,ch_w-6,15,10,paper,true,rtl,true,false);
                    fill(renderer,bx+10,by+25,bw-20,1,SDL_Color{62,102,122,255});

                    // Crest Badges w/ Jersey Swatches & Scene Caption
                    constexpr int crest_w=122;
                    const int lc_x=bx+12,rc_x=bx+bw-12-crest_w;
                    const int cap_x=lc_x+crest_w+8,cap_w=std::max(110,rc_x-cap_x-8);
                    const struct { int px; const std::wstring& label; const ClassicTeamKit& kit; bool home; } crests[2]{
                        {lc_x,sc.display_left_crest,sdec.display_left_kit,!rtl},
                        {rc_x,sc.display_right_crest,sdec.display_right_kit,rtl},
                    };
                    for(const auto& cp:crests) {
                        fill(renderer,cp.px,by+30,crest_w,19,cp.home ? SDL_Color{22,58,88,255} : SDL_Color{68,28,36,255});
                        outline(renderer,{cp.px,by+30,crest_w,19},cp.home ? SDL_Color{96,196,246,255} : SDL_Color{236,118,112,255});
                        const int sw_x=rtl ? (cp.px+crest_w-17) : (cp.px+4);
                        fill(renderer,sw_x,by+34,13,11,sdl_rgb(cp.kit.jersey_primary));
                        fill(renderer,sw_x+4,by+35,5,9,sdl_rgb(cp.kit.jersey_secondary));
                        outline(renderer,{sw_x,by+34,13,11},paper);
                        cache.draw_label(renderer,cp.label,rtl ? (cp.px+3) : (sw_x+16),by+32,crest_w-22,15,10,paper,true,rtl,true,false);
                    }
                    cache.draw_label(renderer,sc.scene_caption,"Pre-Match Scene",
                                     cap_x,by+32,cap_w,16,10,SDL_Color{196,232,216,255},true,rtl,true,false);

                    // Inward-facing Spotlight Portraits (slots 4u & 5u) w/ 3px Active Speaker Strip
                    constexpr int p_sz=76;
                    const int lp_x=bx+24,rp_x=bx+bw-24-p_sz,p_y=by+60;
                    const auto* spr=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
                    fill(renderer,lp_x-4,p_y-4,p_sz+8,p_sz+8,
                         sc.speaker_on_display_left ? SDL_Color{34,76,62,255} : SDL_Color{18,40,56,255});
                    outline(renderer,{lp_x-4,p_y-4,p_sz+8,p_sz+8},
                            sc.speaker_on_display_left ? gold : SDL_Color{78,120,144,255});
                    if(sc.speaker_on_display_left) {
                        fill(renderer,lp_x-4,p_y-4,3,p_sz+8,SDL_Color{255,212,92,255});
                    }
                    cache.draw_portrait_surface(
                        renderer,4u,
                        match.story.render_portrait_surface(sc.display_left_portrait,ClassicPixelFormat::bgra8888,2,spr),
                        lp_x,p_y,p_sz);

                    fill(renderer,rp_x-4,p_y-4,p_sz+8,p_sz+8,
                         !sc.speaker_on_display_left ? SDL_Color{34,76,62,255} : SDL_Color{18,40,56,255});
                    outline(renderer,{rp_x-4,p_y-4,p_sz+8,p_sz+8},
                            !sc.speaker_on_display_left ? gold : SDL_Color{78,120,144,255});
                    if(!sc.speaker_on_display_left) {
                        fill(renderer,rp_x+p_sz+1,p_y-4,3,p_sz+8,SDL_Color{255,212,92,255});
                    }
                    cache.draw_portrait_surface(
                        renderer,5u,
                        match.story.render_portrait_surface(sc.display_right_portrait,ClassicPixelFormat::bgra8888,2,spr),
                        rp_x,p_y,p_sz);

                    // Center Spotlight Speaker Callout w/ Directional Indicator
                    const int mid_x=lp_x+p_sz+16,mid_w=std::max(120,rp_x-mid_x-16);
                    fill(renderer,mid_x,p_y+8,mid_w,58,SDL_Color{16,38,54,255});
                    outline(renderer,{mid_x,p_y+8,mid_w,58},gold);
                    fill(renderer,sc.speaker_on_display_left ? (mid_x+1) : (mid_x+mid_w-4),p_y+9,3,56,gold);
                    fill(renderer,mid_x+12,p_y+12,mid_w-24,16,SDL_Color{24,66,56,255});
                    outline(renderer,{mid_x+12,p_y+12,mid_w-24,16},SDL_Color{88,184,148,255});
                    cache.draw_label(renderer,sdec.speaker_direction_tag,"Speaking",
                                     mid_x+14,p_y+13,mid_w-28,14,10,SDL_Color{198,255,220,255},true,rtl,true,false);
                    cache.draw_label(renderer,sc.speaker_name,"Speaker",mid_x+8,p_y+30,mid_w-16,18,12,gold,true,rtl,true,false);
                    cache.draw_label(renderer,sc.club_tag,"Club",mid_x+8,p_y+49,mid_w-16,14,10,
                                     SDL_Color{174,224,240,255},false,rtl,true,false);

                    // Bottom Framed Dialogue Panel
                    const int bot_y=by+top_h+6,bot_h=bh-top_h-6;
                    fill(renderer,bx,bot_y,bw,bot_h,ink);
                    outline(renderer,{bx,bot_y,bw,bot_h},paper);
                    outline(renderer,{bx+3,bot_y+3,bw-6,bot_h-6},gold);

                    constexpr int spk_w=172,pg_w=68;
                    const int spk_x=rtl ? (bx+bw-12-spk_w) : (bx+12);
                    const int pg_x=rtl ? (bx+12) : (bx+bw-12-pg_w);
                    const int clb_x=rtl ? (pg_x+pg_w+8) : (spk_x+spk_w+8);
                    const int clb_w=std::max(100,bw-24-spk_w-pg_w-16);

                    fill(renderer,spk_x,bot_y+8,spk_w,22,SDL_Color{24,68,58,255});
                    outline(renderer,{spk_x,bot_y+8,spk_w,22},gold);
                    fill(renderer,rtl ? (spk_x+spk_w-3) : spk_x,bot_y+9,3,20,SDL_Color{255,212,92,255});
                    cache.draw_label(renderer,sc.speaker_name,"Speaker",spk_x+5,bot_y+11,spk_w-10,16,12,gold,true,rtl,true,false);
                    cache.draw_label(renderer,sc.club_tag,"Club",clb_x,bot_y+11,clb_w,16,10,
                                     SDL_Color{174,224,240,255},true,rtl,false,false);

                    fill(renderer,pg_x,bot_y+9,pg_w,20,SDL_Color{20,46,66,255});
                    outline(renderer,{pg_x,bot_y+9,pg_w,20},SDL_Color{96,158,186,255});
                    cache.draw_label(renderer,sc.page_indicator,
                                     pg_x+3,bot_y+11,pg_w-6,15,10,paper,true,rtl,true,false);

                    fill(renderer,bx+12,bot_y+34,bw-24,1,SDL_Color{62,102,122,255});
                    cache.draw_label(renderer,sc.dialogue_body,"Story Dialogue",
                                     bx+16,bot_y+40,bw-32,bot_h-76,14,paper,false,rtl,false,true);

                    // Structured Next-Action Button Strip
                    constexpr int act_gap=8;
                    const int act_y=bot_y+bot_h-30,act_h=22;
                    const int act_w=(bw-28-act_gap*2)/3;
                    for(std::size_t col=0u;col<3u;++col) {
                        const auto& act=sdec.story_actions[col];
                        const int ax=bx+14+static_cast<int>(col)*(act_w+act_gap);
                        const SDL_Color abg=act.primary ? SDL_Color{28,82,62,255} : SDL_Color{20,42,58,255};
                        const SDL_Color abd=act.primary ? gold : SDL_Color{76,112,132,255};
                        const SDL_Color afg=act.primary ? SDL_Color{255,244,196,255} : SDL_Color{214,232,226,255};
                        fill(renderer,ax,act_y,act_w,act_h,abg);
                        outline(renderer,{ax,act_y,act_w,act_h},abd);
                        if(act.primary) {
                            fill(renderer,rtl ? (ax+act_w-4) : (ax+1),act_y+2,3,act_h-4,SDL_Color{255,208,84,255});
                        }
                        constexpr int ktag_w=56;
                        const int kx=rtl ? (ax+5) : (ax+act_w-5-ktag_w);
                        fill(renderer,kx,act_y+3,ktag_w,act_h-6,SDL_Color{16,32,44,255});
                        outline(renderer,{kx,act_y+3,ktag_w,act_h-6},act.primary ? gold : SDL_Color{82,118,136,255});
                        cache.draw_label(renderer,act.key_tag,
                                         kx+2,act_y+4,ktag_w-4,act_h-8,9,act.primary ? gold : paper,true,rtl,true,false);
                        const int lx=rtl ? (kx+ktag_w+4) : (ax+8);
                        const int lw=act_w-ktag_w-16;
                        cache.draw_label(renderer,act.label,
                                         lx,act_y+2,lw,act_h-4,11,afg,act.primary,rtl,true,false);
                    }
                }
            }
        }
    }
}

void draw_sdl_story_and_intro_cards(
    SDL_Renderer* renderer,const Match& match,const MatchRuntimeState& state,
    ClassicSdlRenderCache& cache,bool rtl,const SDL_Rect& pitch) {
    if(match.extras.campaign_loop().intro_active()) {
        const auto intro=match.extras.campaign_loop().build_intro_view(match.language,match.extras.difficulty().id);
        const int bx=pitch.x+20,by=pitch.y+12,bw=pitch.w-40,bh=pitch.h-24;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},paper);
        const auto intro_sb=match.extras.build_campaign_stage_badge(state,match.flow,match.language);
        constexpr int intro_sb_w=140;
        const int intro_sb_x=rtl ? (bx+14) : (bx+bw-14-intro_sb_w);
        fill(renderer,intro_sb_x,by+11,intro_sb_w,22,SDL_Color{22,74,56,255});
        outline(renderer,{intro_sb_x,by+11,intro_sb_w,22},gold);
        cache.draw_label(renderer,intro_sb.badge_text,
                         intro_sb_x+4,by+13,intro_sb_w-8,18,10,SDL_Color{196,255,214,255},true,rtl,true,false);
        const int intro_hx=rtl ? (bx+14+intro_sb_w+8) : (bx+14);
        const int intro_hw=std::max(160,bw-28-intro_sb_w-8);
        cache.draw_label(renderer,intro.header,"PRE-MATCH RIVAL INTRO",intro_hx,by+10,intro_hw,24,17,gold,true,rtl,false,false);
        const auto idecor=build_classic_rival_intro_decor_view(
            intro.stage_zero_based,match.sprite_renderer,match.language);
        constexpr int p_size=72;
        const auto* spr=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
        const auto& lslot=rtl ? intro.rival_portrait : intro.hero_portrait;
        const auto& rslot=rtl ? intro.hero_portrait : intro.rival_portrait;
        cache.draw_portrait_surface(renderer,4u,match.story.render_portrait_surface(lslot,ClassicPixelFormat::bgra8888,2,spr),bx+16,by+42,p_size);
        cache.draw_portrait_surface(renderer,5u,match.story.render_portrait_surface(rslot,ClassicPixelFormat::bgra8888,2,spr),bx+bw-16-p_size,by+42,p_size);
        draw_sdl_kit_chip(renderer,bx+16,by+117,p_size/3,p_size-p_size/3,12,rtl ? idecor.rival_kit : idecor.home_kit,paper);
        draw_sdl_kit_chip(renderer,bx+bw-16-p_size,by+117,p_size/3,p_size-p_size/3,12,rtl ? idecor.home_kit : idecor.rival_kit,paper);
        const int cx=bx+16+p_size+12;
        const int cw=std::max(150,bw-32-(p_size+12)*2);
        cache.draw_label(renderer,intro.stage_cup_line,"Stage",cx,by+38,cw,20,14,gold,true,rtl,true,false);
        cache.draw_label(renderer,intro.rival_line,"Rival",cx,by+60,cw,20,14,paper,true,rtl,true,false);
        cache.draw_label(renderer,intro.difficulty_line,"Difficulty",cx,by+81,cw,16,12,SDL_Color{168,232,184,255},true,rtl,true,false);
        if(!intro.difficulty_effect_hint.empty()) {
            fill(renderer,cx+8,by+99,cw-16,18,SDL_Color{20,56,48,255});
            outline(renderer,{cx+8,by+99,cw-16,18},SDL_Color{88,196,144,255});
            cache.draw_label(renderer,intro.difficulty_effect_hint,"Difficulty Effect",
                             cx+12,by+100,cw-24,15,10,SDL_Color{206,248,220,255},false,rtl,true,false);
        }
        cache.draw_label(renderer,intro.record_line,"Record",cx,by+120,cw,15,11,SDL_Color{187,212,198,255},false,rtl,true,false);
        fill(renderer,cx+6,by+138,cw-12,19,SDL_Color{58,28,44,255});
        outline(renderer,{cx+6,by+138,cw-12,19},gold);
        cache.draw_label(renderer,idecor.special_move_badge,"Rival Ace Move",
                         cx+10,by+139,cw-20,16,10,SDL_Color{255,226,154,255},true,rtl,true,false);
        cache.draw_label(renderer,idecor.tactical_hint,"Tactic Hint",
                         bx+20,by+160,bw-40,16,10,SDL_Color{168,226,240,255},false,rtl,true,false);
        if(!intro.password_line.empty()) {
            fill(renderer,bx+20,by+180,bw-40,24,SDL_Color{22,48,64,255});
            outline(renderer,{bx+20,by+180,bw-40,24},gold);
            cache.draw_label(renderer,intro.password_line,"Password",bx+26,by+183,bw-52,18,12,gold,true,rtl,true,false);
        }
        {
            const auto stepper=match.extras.build_campaign_cup_stepper(intro.stage_zero_based,false,match.language);
            const int step_y=by+212,step_h=44,step_bx=bx+20,step_bw=bw-40;
            constexpr int step_gap=6;
            const int node_w=(step_bw-step_gap*4)/5;
            fill(renderer,step_bx,step_y+step_h/2-1,step_bw,2,SDL_Color{72,96,112,255});
            for(std::size_t col=0;col<5u;++col) {
                const auto& st=stepper.steps[col];
                const int nx=step_bx+static_cast<int>(col)*(node_w+step_gap);
                const SDL_Color bg=st.active ? SDL_Color{58,52,24,255} : (st.completed ? SDL_Color{20,66,52,255} : SDL_Color{20,40,54,255});
                const SDL_Color bd=st.active ? gold : (st.completed ? SDL_Color{96,214,152,255} : SDL_Color{72,96,112,255});
                const SDL_Color fg=st.active ? gold : (st.completed ? SDL_Color{178,242,204,255} : SDL_Color{150,174,186,255});
                fill(renderer,nx,step_y,node_w,step_h,bg);
                outline(renderer,{nx,step_y,node_w,step_h},bd);
                const auto num_str=ltr_embed(static_cast<unsigned>(st.cup_index)+1u,rtl);
                cache.draw_label(renderer,num_str,std::to_string(static_cast<unsigned>(st.cup_index)+1u),
                                 nx+4,step_y+4,node_w-8,14,11,bd,true,rtl,true,false);
                if(st.completed) {
                    const int ck_x=rtl ? (nx+6) : (nx+node_w-14);
                    const int ck_y=step_y+6;
                    SDL_SetRenderDrawColor(renderer,140,242,186,255);
                    SDL_RenderDrawLine(renderer,ck_x,ck_y+4,ck_x+3,ck_y+7);
                    SDL_RenderDrawLine(renderer,ck_x+3,ck_y+7,ck_x+8,ck_y+1);
                }
                cache.draw_label(renderer,st.label,"Cup",nx+4,step_y+21,node_w-8,20,11,fg,
                                 st.active || st.completed,rtl,true,false);
            }
        }
        {
            const auto sdec=build_classic_story_intermission_decor_view(
                intro.stage_zero_based,match.sprite_renderer,true,match.language);
            constexpr int act_gap=6;
            const int act_y=by+bh-31,act_h=22;
            const int act_w=(bw-28-act_gap*3)/4;
            for(std::size_t col=0u;col<4u;++col) {
                const auto& act=sdec.intro_actions[col];
                const int ax=bx+14+static_cast<int>(col)*(act_w+act_gap);
                const SDL_Color abg=act.primary ? SDL_Color{28,82,62,255} : SDL_Color{20,42,58,255};
                const SDL_Color abd=act.primary ? gold : SDL_Color{76,112,132,255};
                const SDL_Color afg=act.primary ? SDL_Color{255,244,196,255} : SDL_Color{214,232,226,255};
                fill(renderer,ax,act_y,act_w,act_h,abg);
                outline(renderer,{ax,act_y,act_w,act_h},abd);
                if(act.primary) {
                    fill(renderer,rtl ? (ax+act_w-4) : (ax+1),act_y+2,3,act_h-4,SDL_Color{255,208,84,255});
                }
                constexpr int ktag_w=38;
                const int kx=rtl ? (ax+4) : (ax+act_w-4-ktag_w);
                fill(renderer,kx,act_y+3,ktag_w,act_h-6,SDL_Color{16,32,44,255});
                outline(renderer,{kx,act_y+3,ktag_w,act_h-6},act.primary ? gold : SDL_Color{82,118,136,255});
                cache.draw_label(renderer,act.key_tag,
                                 kx+2,act_y+4,ktag_w-4,act_h-8,9,act.primary ? gold : paper,true,rtl,true,false);
                const int lx=rtl ? (kx+ktag_w+4) : (ax+7);
                const int lw=act_w-ktag_w-13;
                cache.draw_label(renderer,act.label,
                                 lx,act_y+2,lw,act_h-4,10,afg,act.primary,rtl,true,false);
            }
        }
    }
    if(match.debug_overlay) {
        const auto ball=match_ball_view(state);
        const std::wstring mod_id=match.mod_manager.has_mod()
            ? classic_story_utf8_to_wide(match.mod_manager.manifest().pack_id)
            : std::wstring{};
        const std::wstring wdbg=build_classic_debug_overlay_primary_line(
            state,
            match.extras.shader_label(ClassicLanguage::english),
            match.extras.difficulty_badge(ClassicLanguage::english),
            mod_id);
        const std::uint16_t cam_focus_x=match.has_smoothed_follow_x
            ? match.smoothed_follow_x_8_8
            : static_cast<std::uint16_t>(static_cast<std::uint16_t>(ball.x)<<8u);
        const std::wstring wsfx=build_classic_debug_foundation_suffix(
            match.foundation,
            match.sprite_renderer ? &*match.sprite_renderer : nullptr,
            &match.audio_mixer,
            match.camera_mode,
            cam_focus_x);
        if(!wsfx.empty()) {
            const std::wstring sfx_line=(wsfx.front()==L' ') ? wsfx.substr(1) : wsfx;
            fill(renderer,pitch.x,pitch.y-31,pitch.w,29,ink);
            outline(renderer,{pitch.x,pitch.y-31,pitch.w,29},SDL_Color{76,126,148,255});
            cache.draw_label(renderer,wdbg,pitch.x+6,pitch.y-29,pitch.w-12,13,9,gold,false,false,false,false);
            cache.draw_label(renderer,sfx_line,pitch.x+6,pitch.y-16,pitch.w-12,13,9,SDL_Color{168,242,206,255},true,false,false,false);
        } else {
            fill(renderer,pitch.x,pitch.y-24,pitch.w,20,ink);
            cache.draw_label(renderer,wdbg,pitch.x+6,pitch.y-22,pitch.w-12,16,10,gold,false,false,false,false);
        }
    }
    if(match.story.active()) {
        const auto box=match.story.current_box_view(match.language);
        const int bx=pitch.x+14,by=pitch.y+pitch.h-150,bw=pitch.w-28,bh=138;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},paper);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},gold);
        constexpr int portrait_size=80;
        constexpr int portrait_pad=88;
        const auto* spr=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
        if(box.display_left_portrait.visible) {
            const auto surf=match.story.render_portrait_surface(box.display_left_portrait,ClassicPixelFormat::bgra8888,2,spr);
            cache.draw_portrait_surface(renderer,0u,surf,bx+10,by+12,portrait_size);
        }
        if(box.display_right_portrait.visible) {
            const auto surf=match.story.render_portrait_surface(box.display_right_portrait,ClassicPixelFormat::bgra8888,2,spr);
            cache.draw_portrait_surface(renderer,1u,surf,bx+bw-10-portrait_size,by+12,portrait_size);
        }
        const int text_left=bx+14+(box.display_left_portrait.visible ? portrait_pad : 0);
        const int text_right=bx+bw-14-(box.display_right_portrait.visible ? portrait_pad : 0);
        const int text_w=std::max(140,text_right-text_left);
        if(!box.speaker.empty()) {
            const int badge_reserve=box.status_badge.empty() ? 0 : 148;
            const int sx=box.right_to_left ? (text_left+badge_reserve) : text_left;
            const int sw=std::max(80,text_w-badge_reserve);
            fill(renderer,box.right_to_left ? (sx+sw-3) : sx,by+11,3,20,gold);
            cache.draw_label(renderer,box.speaker,"Speaker",box.right_to_left ? sx : (sx+6),by+10,std::max(60,sw-8),22,16,gold,true,box.right_to_left,false,false);
        }
        if(!box.status_badge.empty()) {
            const int badge_x=box.right_to_left ? text_left : (text_right-140);
            cache.draw_label(renderer,box.status_badge,"AUTO",badge_x,by+10,140,20,13,paper,true,box.right_to_left,false,false);
        }
        const int body_h=box.waiting_for_choice
            ? (box.extra_info_line.empty() ? 46 : 32)
            : (box.extra_info_line.empty() ? 74 : 56);
        cache.draw_label(renderer,box.body_with_indicator,"Story dialogue",text_left,by+36,text_w,body_h,16,paper,false,box.right_to_left,false,true);
        if(!box.extra_info_line.empty()) {
            const int hint_y=by+(box.waiting_for_choice ? 69 : 94);
            cache.draw_label(renderer,box.extra_info_line,"Hint",text_left,hint_y,text_w,16,12,SDL_Color{154,224,238,255},false,box.right_to_left,true,false);
        }
        if(box.waiting_for_choice && !box.choice_labels.empty()) {
            const std::size_t n_ch=std::min<std::size_t>(box.choice_labels.size(),4u);
            const int col_w=std::max(36,text_w/static_cast<int>(std::max<std::size_t>(1u,n_ch)));
            const int ch_px=(n_ch>=4u) ? 13 : 15;
            for(std::size_t i=0;i<n_ch;++i) {
                const bool selected=i==box.selected_choice_index;
                const int cx=box.right_to_left ? (text_right-(static_cast<int>(i)+1)*col_w) : (text_left+static_cast<int>(i)*col_w);
                cache.draw_label(renderer,classic_menu_item_text(box.choice_labels[i],selected,match.language),"Choice",cx,by+86,col_w-4,22,ch_px,selected?gold:paper,selected,box.right_to_left,true,false);
            }
        }
        cache.draw_label(renderer,box.controls_hint,"Z Next | F4 Auto | Tab Speed | X Skip",text_left,by+bh-22,text_w,16,12,paper,false,box.right_to_left,false,false);
    }
}

bool draw_sdl_frontend_and_modals(
    SDL_Renderer* renderer,int width,const Match& match,bool paused,const std::string& message,
    ClassicSdlRenderCache& cache,const MatchRuntimeState& state,bool rtl,bool rebirth_fx,
    const SDL_Rect& pitch,bool ct2_viewport_active) {
    const auto& session=state.session;
    const auto& field=session.current.field;
    if(match.extras.frontend_active()) {
        const auto& shell=match.extras.frontend_shell();
        const std::wstring mod_title=match.mod_manager.has_mod()
            ? compact_classic_mod_pill_label(classic_mod_display_title(match.mod_manager.manifest(),match.language))
            : std::wstring{};
        const auto dash=match.extras.build_frontend_dashboard(
            match.audio_mixer,match.mod_manager.has_mod(),mod_title,match.language);
        const auto& cprog=match.extras.campaign_loop().progress();
        const auto mod_insp=build_classic_mod_pack_card_inspect_decor(
            match.mod_manager.has_mod() ? match.mod_manager.mod_root() : fs::path{},match.language);
        ClassicTitleModeDecorInput tdec_in{};
        tdec_in.difficulty_id=match.extras.difficulty().id;
        tdec_in.difficulty_badge=dash.profile_pills[rtl ? 3u : 1u].value;
        tdec_in.mod_active=match.mod_manager.has_mod();
        tdec_in.has_wav_audio_pack=match.audio_mixer.loaded_pack_info().has_value() || mod_insp.has_audio_pack;
        tdec_in.shader_count=mod_insp.validated_shader_count>0u
            ? mod_insp.validated_shader_count
            : (dash.profile_pills[2].highlighted ? 1u : 0u);
        tdec_in.current_stage_one_based=static_cast<std::uint8_t>(std::min<unsigned>(match.extras.selected_campaign_stage()+1u,34u));
        tdec_in.unlocked_stages=static_cast<std::uint8_t>(std::min<unsigned>(cprog.highest_unlocked_stage+1u,34u));
        tdec_in.has_password_slot=!cprog.last_password.empty() || !match.extras.campaign_loop().cached_continue_password().empty() ||
            cprog.campaign.total_matches_played>0u;
        tdec_in.mod_title=mod_title;
        const auto tdec=build_classic_title_mode_decor_view(tdec_in,match.language);

        const bool compact=(pitch.h<420);
        const int bx=pitch.x+8,by=pitch.y+4,bw=pitch.w-16,bh=pitch.h-8;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},SDL_Color{64,104,124,255});

        if(match.codex_open) {
            ClassicCodexDecorInput cin{};
            cin.selected_stage0=match.extras.selected_campaign_stage();
            cin.highest_unlocked0=cprog.highest_unlocked_stage;
            cin.current_campaign_stage0=cprog.campaign.current_stage;
            cin.difficulty_id=match.extras.difficulty().id;
            cin.difficulty_label=match.extras.difficulty_badge(match.language);
            cin.rebirth_active=tdec.rebirth_active;
            cin.sprite_pack=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
            cin.language=match.language;
            const auto cview=build_classic_codex_decor_view(cin);

            fill(renderer,cview.active_edge_on_right ? (bx+bw-4) : (bx+1),by+4,3,std::max(8,bh-8),gold);
            const int inner_x=bx+10,inner_w=bw-20;

            constexpr int stg_bdg_w=104,cup_bdg_w=156;
            const int stg_bdg_x=rtl ? (inner_x+inner_w-stg_bdg_w) : inner_x;
            const int cup_bdg_x=rtl ? inner_x : (inner_x+inner_w-cup_bdg_w);
            const int hdr_x=rtl ? (cup_bdg_x+cup_bdg_w+6) : (stg_bdg_x+stg_bdg_w+6);
            const int hdr_w=std::max(90,inner_w-stg_bdg_w-cup_bdg_w-12);
            fill(renderer,stg_bdg_x,by+7,stg_bdg_w,19,SDL_Color{20,52,72,255});
            outline(renderer,{stg_bdg_x,by+7,stg_bdg_w,19},SDL_Color{96,178,214,255});
            cache.draw_label(renderer,cview.stage_badge,
                             stg_bdg_x+3,by+8,stg_bdg_w-6,17,9,SDL_Color{188,236,252,255},true,rtl,true,false);
            cache.draw_label(renderer,cview.header_title,
                             hdr_x,by+6,hdr_w,20,12,gold,true,rtl,true,false);
            fill(renderer,cup_bdg_x,by+7,cup_bdg_w,19,SDL_Color{48,42,18,255});
            outline(renderer,{cup_bdg_x,by+7,cup_bdg_w,19},gold);
            cache.draw_label(renderer,cview.cup_and_diff_pill,
                             cup_bdg_x+4,by+8,cup_bdg_w-8,17,9,gold,true,rtl,true,false);

            const int hero_y=by+30,hero_h=compact ? 116 : 126;
            fill(renderer,inner_x,hero_y,inner_w,hero_h,SDL_Color{14,34,48,255});
            outline(renderer,{inner_x,hero_y,inner_w,hero_h},SDL_Color{76,128,152,255});
            fill(renderer,rtl ? (inner_x+inner_w-3) : inner_x,hero_y,3,hero_h,gold);
            draw_sdl_kit_chip(renderer,inner_x+10,hero_y+6,12,8,15,cview.display_left_kit,paper);
            draw_sdl_kit_chip(renderer,inner_x+inner_w-30,hero_y+6,12,8,15,cview.display_right_kit,paper);
            cache.draw_label(renderer,cview.rival_team_title,
                             inner_x+36,hero_y+4,inner_w-72,20,13,paper,true,rtl,true,false);

            const int pgap=8,pw=(inner_w-24-pgap)/2;
            const int ace_x=rtl ? (inner_x+12+pw+pgap) : (inner_x+12);
            const int sp_x=rtl ? (inner_x+12) : (inner_x+12+pw+pgap);
            fill(renderer,ace_x,hero_y+29,pw,20,SDL_Color{20,58,64,255});
            outline(renderer,{ace_x,hero_y+29,pw,20},SDL_Color{96,214,152,255});
            cache.draw_label(renderer,cview.captain_ace_badge,
                             ace_x+4,hero_y+31,pw-8,16,9,SDL_Color{188,246,214,255},true,rtl,true,false);
            fill(renderer,sp_x,hero_y+29,pw,20,SDL_Color{58,28,44,255});
            outline(renderer,{sp_x,hero_y+29,pw,20},gold);
            cache.draw_label(renderer,cview.special_move_badge,
                             sp_x+4,hero_y+31,pw-8,16,9,gold,true,rtl,true,false);

            fill(renderer,inner_x+12,hero_y+54,inner_w-24,19,SDL_Color{20,46,66,255});
            outline(renderer,{inner_x+12,hero_y+54,inner_w-24,19},SDL_Color{96,178,214,255});
            cache.draw_label(renderer,cview.diff_modifier_badge,
                             inner_x+16,hero_y+55,inner_w-32,17,9,SDL_Color{188,236,252,255},true,rtl,true,false);
            cache.draw_label(renderer,cview.bio_summary,
                             inner_x+12,hero_y+78,inner_w-24,hero_h-82,10,paper,false,rtl,true,false);

            const int gk_y=hero_y+hero_h+8,gk_h=compact ? 104 : 114;
            fill(renderer,inner_x,gk_y,inner_w,gk_h,SDL_Color{16,38,52,255});
            outline(renderer,{inner_x,gk_y,inner_w,gk_h},SDL_Color{84,152,164,255});
            fill(renderer,rtl ? (inner_x+inner_w-3) : inner_x,gk_y,3,gk_h,SDL_Color{96,214,152,255});

            constexpr int ovr_w=108;
            const int ovr_x=rtl ? (inner_x+12) : (inner_x+inner_w-12-ovr_w);
            const int gkh_x=rtl ? (ovr_x+ovr_w+8) : (inner_x+12);
            const int gkh_w=std::max(120,inner_w-24-ovr_w-8);
            fill(renderer,ovr_x,gk_y+6,ovr_w,20,SDL_Color{52,46,20,255});
            outline(renderer,{ovr_x,gk_y+6,ovr_w,20},gold);
            cache.draw_label(renderer,cview.keeper_rating_text,
                             ovr_x+4,gk_y+8,ovr_w-8,16,9,gold,true,rtl,true,false);
            const std::wstring gk_headline=cview.keeper_header+L" \u00B7 "+cview.keeper_tier_badge;
            cache.draw_label(renderer,gk_headline,
                             gkh_x,gk_y+7,gkh_w,19,10,SDL_Color{188,246,214,255},true,rtl,false,false);

            for(int bki=0;bki<2;++bki) {
                const int by_row=bki==0 ? (gk_y+32) : (gk_y+66);
                const std::wstring& lbl=bki==0 ? cview.keeper_catch_label : cview.keeper_punch_label;
                const std::uint8_t pct=bki==0 ? cview.keeper_catch_pct : cview.keeper_punch_pct;
                const SDL_Color bar_col=bki==0 ? SDL_Color{72,216,144,255} : SDL_Color{242,188,68,255};
                cache.draw_label(renderer,lbl,
                                 inner_x+12,by_row,inner_w-24,15,9,paper,false,rtl,false,false);
                const int bar_x=inner_x+12,bar_y=by_row+16,bar_w=inner_w-24,bar_h=9;
                fill(renderer,bar_x,bar_y,bar_w,bar_h,SDL_Color{10,22,30,255});
                outline(renderer,{bar_x,bar_y,bar_w,bar_h},SDL_Color{72,110,128,255});
                const int fw=std::max(4,bar_w*static_cast<int>(pct)/100);
                fill(renderer,rtl ? (bar_x+bar_w-fw) : bar_x,bar_y+1,fw,bar_h-2,bar_col);
            }

            const int ctrl_h=20,ctrl_y=by+bh-24;
            constexpr int agap=6;
            const int act_w=(inner_w-agap*3)/4;
            for(std::size_t col=0u;col<4u;++col) {
                const auto& fp=cview.footer_pills[col];
                const int ax=inner_x+static_cast<int>(col)*(act_w+agap);
                const SDL_Color bg=fp.primary ? SDL_Color{24,78,62,255} : SDL_Color{18,40,56,255};
                const SDL_Color bd=fp.primary ? gold : SDL_Color{76,122,148,255};
                fill(renderer,ax,ctrl_y,act_w,ctrl_h,bg);
                outline(renderer,{ax,ctrl_y,act_w,ctrl_h},bd);
                if(fp.primary) {
                    fill(renderer,rtl ? (ax+act_w-3) : ax,ctrl_y,3,ctrl_h,gold);
                }
                cache.draw_label(renderer,fp.full_text,
                                 ax+3,ctrl_y+2,act_w-6,ctrl_h-4,9,fp.primary ? gold : paper,fp.primary,rtl,true,false);
            }
        } else if(shell.current_screen()==agy::FrontEndScreen::CampaignMenu) {
            ClassicCampaignBracketDecorInput bin{};
            bin.selected_stage0=match.extras.selected_campaign_stage();
            bin.highest_unlocked0=cprog.highest_unlocked_stage;
            bin.current_campaign_stage0=cprog.campaign.current_stage;
            bin.difficulty_label=match.extras.difficulty_badge(match.language);
            bin.rebirth_active=tdec.rebirth_active;
            bin.sprite_pack=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
            bin.language=match.language;
            const auto bview=build_classic_campaign_bracket_decor_view(bin);

            fill(renderer,bview.active_edge_on_right ? (bx+bw-4) : (bx+1),by+4,3,std::max(8,bh-8),gold);
            const int inner_x=bx+10,inner_w=bw-20;

            constexpr int stg_bdg_w=108,stat_bdg_w=92;
            const int stg_bdg_x=rtl ? (inner_x+inner_w-stg_bdg_w) : inner_x;
            const int stat_bdg_x=rtl ? inner_x : (inner_x+inner_w-stat_bdg_w);
            const int hdr_x=rtl ? (stat_bdg_x+stat_bdg_w+6) : (stg_bdg_x+stg_bdg_w+6);
            const int hdr_w=std::max(100,inner_w-stg_bdg_w-stat_bdg_w-12);
            fill(renderer,stg_bdg_x,by+7,stg_bdg_w,19,SDL_Color{20,52,72,255});
            outline(renderer,{stg_bdg_x,by+7,stg_bdg_w,19},SDL_Color{96,178,214,255});
            cache.draw_label(renderer,bview.stage_badge,
                             stg_bdg_x+3,by+8,stg_bdg_w-6,17,9,SDL_Color{188,236,252,255},true,rtl,true,false);
            cache.draw_label(renderer,bview.header_title,
                             hdr_x,by+6,hdr_w,20,12,gold,true,rtl,true,false);
            const bool sel_done=(bin.selected_stage0<bin.current_campaign_stage0);
            const SDL_Color sbg=sel_done ? SDL_Color{20,76,56,255} : SDL_Color{48,42,18,255};
            const SDL_Color sbd=sel_done ? SDL_Color{96,224,158,255} : gold;
            fill(renderer,stat_bdg_x,by+7,stat_bdg_w,19,sbg);
            outline(renderer,{stat_bdg_x,by+7,stat_bdg_w,19},sbd);
            cache.draw_label(renderer,bview.status_pill,
                             stat_bdg_x+3,by+8,stat_bdg_w-6,17,9,sel_done ? SDL_Color{196,255,216,255} : gold,true,rtl,true,false);

            const int mu_y=by+30,mu_h=compact ? 50 : 58;
            fill(renderer,inner_x,mu_y,inner_w,mu_h,SDL_Color{14,34,48,255});
            outline(renderer,{inner_x,mu_y,inner_w,mu_h},SDL_Color{76,128,152,255});
            fill(renderer,rtl ? (inner_x+inner_w-3) : inner_x,mu_y,3,mu_h,gold);
            draw_sdl_kit_chip(renderer,inner_x+8,mu_y+6,10,6,13,bview.display_left_kit,paper);
            draw_sdl_kit_chip(renderer,inner_x+inner_w-24,mu_y+6,10,6,13,bview.display_right_kit,paper);
            cache.draw_label(renderer,bview.matchup_line,
                             inner_x+30,mu_y+4,inner_w-60,18,12,paper,true,rtl,true,false);

            const int tag_y=mu_y+25,tag_gap=8,tag_w=(inner_w-24-tag_gap)/2;
            const int gk_x=rtl ? (inner_x+12+tag_w+tag_gap) : (inner_x+12);
            const int sp_x=rtl ? (inner_x+12) : (inner_x+12+tag_w+tag_gap);
            fill(renderer,gk_x,tag_y,tag_w,19,SDL_Color{20,58,72,255});
            outline(renderer,{gk_x,tag_y,tag_w,19},SDL_Color{96,214,152,255});
            cache.draw_label(renderer,bview.keeper_preview_tag,
                             gk_x+4,tag_y+2,tag_w-8,15,9,SDL_Color{188,246,214,255},true,rtl,true,false);
            fill(renderer,sp_x,tag_y,tag_w,19,SDL_Color{58,28,44,255});
            outline(renderer,{sp_x,tag_y,tag_w,19},gold);
            cache.draw_label(renderer,bview.special_move_tag,
                             sp_x+4,tag_y+2,tag_w-8,15,9,gold,true,rtl,true,false);

            const int cup_y=mu_y+mu_h+6,cup_h=compact ? 42 : 48;
            constexpr int cgap=5;
            const int cw=(inner_w-cgap*4)/5;
            fill(renderer,inner_x+12,cup_y+cup_h/2-1,inner_w-24,2,SDL_Color{62,92,110,255});
            for(std::size_t col=0u;col<5u;++col) {
                const auto& node=bview.cup_nodes[col];
                const int nx=inner_x+static_cast<int>(col)*(cw+cgap);
                const SDL_Color nbg=node.active ? SDL_Color{52,46,20,255}
                    : (node.completed ? SDL_Color{18,64,50,255} : SDL_Color{18,38,52,255});
                const SDL_Color nbd=node.active ? gold
                    : (node.completed ? SDL_Color{96,214,152,255} : SDL_Color{72,102,120,255});
                fill(renderer,nx,cup_y,cw,cup_h,nbg);
                outline(renderer,{nx,cup_y,cw,cup_h},nbd);
                if(node.active) {
                    fill(renderer,rtl ? (nx+cw-3) : nx,cup_y+1,3,cup_h-2,gold);
                }
                cache.draw_label(renderer,node.stage_span_tag,
                                 nx+4,cup_y+3,cw-8,14,9,nbd,true,rtl,true,false);
                cache.draw_label(renderer,node.cup_title,
                                 nx+4,cup_y+18,cw-8,cup_h-21,9,node.active ? gold : paper,node.active || node.completed,rtl,true,false);
            }

            const int pip_y=cup_y+cup_h+6,pip_h=28;
            const int lbl_pip_w=92;
            const int lbl_pip_x=rtl ? (inner_x+inner_w-lbl_pip_w) : inner_x;
            const int pips_x=rtl ? inner_x : (inner_x+lbl_pip_w+6);
            const int pips_w=std::max(120,inner_w-lbl_pip_w-6);
            fill(renderer,lbl_pip_x,pip_y,lbl_pip_w,pip_h,SDL_Color{16,38,52,255});
            outline(renderer,{lbl_pip_x,pip_y,lbl_pip_w,pip_h},SDL_Color{84,124,144,255});
            cache.draw_label(renderer,bview.tier_road_label,
                             lbl_pip_x+4,pip_y+5,lbl_pip_w-8,18,9,gold,true,rtl,true,false);
            const std::size_t pcnt=std::max<std::size_t>(1u,bview.active_cup_pips.size());
            constexpr int pgap=4;
            const int pw=(pips_w-pgap*static_cast<int>(pcnt-1u))/static_cast<int>(pcnt);
            for(std::size_t pi=0u;pi<bview.active_cup_pips.size();++pi) {
                const auto& pip=bview.active_cup_pips[pi];
                const int px_p=pips_x+static_cast<int>(pi)*(pw+pgap);
                const SDL_Color pbg=pip.selected ? SDL_Color{58,50,22,255}
                    : (pip.completed ? SDL_Color{20,72,54,255} : (pip.unlocked ? SDL_Color{22,46,64,255} : SDL_Color{26,30,38,255}));
                const SDL_Color pbd=pip.selected ? gold
                    : (pip.completed ? SDL_Color{96,224,158,255} : (pip.unlocked ? SDL_Color{96,158,186,255} : SDL_Color{76,84,96,255}));
                fill(renderer,px_p,pip_y,pw,pip_h,pbg);
                outline(renderer,{px_p,pip_y,pw,pip_h},pbd);
                if(pip.selected)fill(renderer,px_p+2,pip_y+pip_h-3,std::max(4,pw-4),2,gold);
                cache.draw_label(renderer,pip.num_tag,
                                 px_p+2,pip_y+4,std::max(8,pw-4),18,10,pip.selected ? gold : paper,pip.selected,rtl,true,false);
            }

            const int menu_y=pip_y+pip_h+6;
            const int ctrl_h=20,ctrl_y=by+bh-24;
            const int avail_menu=std::max(40,ctrl_y-menu_y-6);
            const auto count=shell.current_option_count();
            const auto focus=shell.focused_index();
            const int row_h=std::min(22,std::max(16,avail_menu/std::max(1,static_cast<int>(std::min<std::size_t>(count,4u)))));
            for(std::size_t idx=0u;idx<count && idx<4u;++idx) {
                const bool sel=(idx==focus);
                const int ry=menu_y+static_cast<int>(idx)*row_h;
                if(sel) {
                    fill(renderer,inner_x,ry,inner_w,row_h-1,SDL_Color{22,56,64,255});
                    outline(renderer,{inner_x,ry,inner_w,row_h-1},gold);
                    fill(renderer,rtl ? (inner_x+inner_w-3) : inner_x,ry,3,row_h-1,gold);
                }
                const auto line=classic_menu_item_text(classic_story_utf8_to_wide(shell.option_label(idx)),sel,match.language);
                cache.draw_label(renderer,line,"Item",inner_x+8,ry+1,inner_w-16,row_h-3,11,sel ? gold : paper,sel,rtl,false,false);
            }

            constexpr int agap=6;
            const int act_w=(inner_w-agap*3)/4;
            for(std::size_t col=0u;col<4u;++col) {
                const auto& fp=bview.footer_pills[col];
                const int ax=inner_x+static_cast<int>(col)*(act_w+agap);
                const SDL_Color bg=fp.primary ? SDL_Color{24,78,62,255} : SDL_Color{18,40,56,255};
                const SDL_Color bd=fp.primary ? gold : SDL_Color{76,122,148,255};
                fill(renderer,ax,ctrl_y,act_w,ctrl_h,bg);
                outline(renderer,{ax,ctrl_y,act_w,ctrl_h},bd);
                if(fp.primary) {
                    fill(renderer,rtl ? (ax+act_w-3) : ax,ctrl_y,3,ctrl_h,gold);
                }
                cache.draw_label(renderer,fp.full_text,
                                 ax+3,ctrl_y+2,act_w-6,ctrl_h-4,9,fp.primary ? gold : paper,fp.primary,rtl,true,false);
            }
        } else {
        cache.draw_label(renderer,classic_story_utf8_to_wide(shell.current_title()),"Menu",bx+14,by+5,bw-28,19,14,gold,true,rtl,true,false);

        const int inner_x=bx+10,inner_w=bw-20;
        const int mode_y=by+26,mode_h=compact ? 42 : 52,mode_gap=8;
        const int mode_w=(inner_w-mode_gap)/2;
        for(std::size_t mc=0u;mc<2u;++mc) {
            const auto& card=tdec.mode_cards[mc];
            const int mx=inner_x+static_cast<int>(mc)*(mode_w+mode_gap);
            const SDL_Color mbg=card.active
                ? (card.is_rebirth ? SDL_Color{26,52,72,255} : SDL_Color{20,64,50,255})
                : SDL_Color{14,32,46,255};
            const SDL_Color mbd=card.active ? gold : SDL_Color{66,104,126,255};
            fill(renderer,mx,mode_y,mode_w,mode_h,mbg);
            outline(renderer,{mx,mode_y,mode_w,mode_h},mbd);
            if(card.active) {
                fill(renderer,rtl ? (mx+mode_w-3) : mx,mode_y,3,mode_h,gold);
            }
            constexpr int badge_w=92;
            const int bdg_x=rtl ? (mx+6) : (mx+mode_w-6-badge_w);
            const int ttl_x=rtl ? (mx+6+badge_w+4) : (mx+8);
            const int ttl_w=std::max(80,mode_w-14-badge_w-4);
            cache.draw_label(renderer,card.title,ttl_x,mode_y+3,ttl_w,17,11,
                             card.active ? gold : paper,true,rtl,false,false);
            fill(renderer,bdg_x,mode_y+3,badge_w,16,card.active ? SDL_Color{34,76,56,255} : SDL_Color{22,44,60,255});
            outline(renderer,{bdg_x,mode_y+3,badge_w,16},card.active ? gold : SDL_Color{82,120,142,255});
            cache.draw_label(renderer,card.badge,bdg_x+3,mode_y+4,badge_w-6,14,9,
                             card.active ? SDL_Color{255,232,138,255} : SDL_Color{180,214,228,255},true,rtl,true,false);
            cache.draw_label(renderer,card.subtitle,mx+8,mode_y+22,mode_w-16,mode_h-24,10,
                             card.active ? paper : SDL_Color{170,202,216,255},false,rtl,false,false);
        }

        const auto count=shell.current_option_count();
        const auto focus=shell.focused_index();
        const std::size_t kMaxRows=compact ? 6u : 7u;
        const std::size_t start_idx=(count>kMaxRows && focus>3u)
            ? std::min(focus-3u,count-kMaxRows)
            : 0u;
        const int menu_y=mode_y+mode_h+4;
        const int row_step=compact ? 17 : 21;
        for(std::size_t row=0u;row<kMaxRows && (start_idx+row)<count;++row) {
            const std::size_t idx=start_idx+row;
            const bool sel=(idx==focus);
            const int ry=menu_y+static_cast<int>(row)*row_step;
            if(sel) {
                fill(renderer,inner_x,ry,inner_w,row_step-1,SDL_Color{22,56,64,255});
                outline(renderer,{inner_x,ry,inner_w,row_step-1},SDL_Color{164,146,72,255});
                fill(renderer,rtl ? (inner_x+inner_w-3) : inner_x,ry,3,row_step-1,gold);
            }
            const auto line=classic_menu_item_text(classic_story_utf8_to_wide(shell.option_label(idx)),sel,match.language);
            cache.draw_label(renderer,line,"Item",inner_x+8,ry+1,inner_w-16,row_step-3,compact ? 11 : 12,sel?gold:paper,sel,rtl,false,false);
        }

        const int ctrl_h=21,ctrl_y=by+bh-24;
        const int hint_y=by+bh-41;
        const int prof_h=35,prof_y=hint_y-prof_h-4;
        const int stg_h=24,stg_y=prof_y-stg_h-4;
        const int desc_h=compact ? 30 : 38,desc_y=stg_y-desc_h-4;

        fill(renderer,inner_x,desc_y,inner_w,desc_h,SDL_Color{12,30,44,255});
        outline(renderer,{inner_x,desc_y,inner_w,desc_h},SDL_Color{76,128,152,255});
        fill(renderer,rtl ? (inner_x+inner_w-4) : inner_x,desc_y,4,desc_h,gold);
        cache.draw_label(renderer,dash.description_badge,"SELECTED ACTION",inner_x+10,desc_y+2,inner_w-20,13,9,gold,true,rtl,false,false);
        cache.draw_label(renderer,dash.focused_description,"Action description",inner_x+10,desc_y+14,inner_w-20,desc_h-16,10,paper,false,rtl,false,true);

        const auto ssel=build_classic_campaign_stage_select_view(
            match.extras.selected_campaign_stage(),cprog.highest_unlocked_stage,cprog.campaign.current_stage,
            match.sprite_renderer,match.language);
        fill(renderer,inner_x,stg_y,inner_w,stg_h,SDL_Color{16,42,56,255});
        outline(renderer,{inner_x,stg_y,inner_w,stg_h},gold);
        {
            constexpr int tier_w=96,st_w=82,sw_sz=10;
            const int tier_x=rtl ? (inner_x+inner_w-4-tier_w) : (inner_x+4);
            const int stat_x=rtl ? (inner_x+4) : (inner_x+inner_w-4-st_w);
            const int sw_h_x=rtl ? (tier_x-4-sw_sz) : (tier_x+tier_w+4);
            const int sw_a_x=rtl ? (sw_h_x-3-sw_sz) : (sw_h_x+sw_sz+3);
            const int mid_l=rtl ? (stat_x+st_w+4) : (sw_a_x+sw_sz+4);
            const int mid_r=rtl ? (sw_a_x-4) : (stat_x-4);
            fill(renderer,tier_x,stg_y+3,tier_w,stg_h-7,SDL_Color{24,62,78,255});
            outline(renderer,{tier_x,stg_y+3,tier_w,stg_h-7},SDL_Color{96,178,214,255});
            cache.draw_label(renderer,ssel.tier_badge,"Tier",tier_x+2,stg_y+4,tier_w-4,stg_h-9,9,SDL_Color{188,236,252,255},true,rtl,true,false);

            fill(renderer,sw_h_x,stg_y+5,sw_sz,sw_sz,sdl_rgb(ssel.home_kit.jersey_primary));
            fill(renderer,sw_h_x+sw_sz/3,stg_y+6,std::max(2,sw_sz/3),sw_sz-2,sdl_rgb(ssel.home_kit.jersey_secondary));
            outline(renderer,{sw_h_x,stg_y+5,sw_sz,sw_sz},paper);
            fill(renderer,sw_a_x,stg_y+5,sw_sz,sw_sz,sdl_rgb(ssel.rival_kit.jersey_primary));
            fill(renderer,sw_a_x+sw_sz/3,stg_y+6,std::max(2,sw_sz/3),sw_sz-2,sdl_rgb(ssel.rival_kit.jersey_secondary));
            outline(renderer,{sw_a_x,stg_y+5,sw_sz,sw_sz},paper);

            const SDL_Color st_bg=ssel.completed ? SDL_Color{20,76,56,255} : (ssel.unlocked ? SDL_Color{56,48,20,255} : SDL_Color{68,26,32,255});
            const SDL_Color st_bd=ssel.completed ? SDL_Color{96,224,158,255} : (ssel.unlocked ? gold : SDL_Color{224,104,104,255});
            fill(renderer,stat_x,stg_y+3,st_w,stg_h-7,st_bg);
            outline(renderer,{stat_x,stg_y+3,st_w,stg_h-7},st_bd);
            cache.draw_label(renderer,ssel.status_badge,"Status",stat_x+2,stg_y+4,st_w-4,stg_h-9,9,
                             ssel.completed ? SDL_Color{196,255,216,255} : (ssel.unlocked ? gold : SDL_Color{255,198,194,255}),
                             true,rtl,true,false);

            cache.draw_label(renderer,match.extras.frontend_stage_selector_line(match.language),"Stage Selector",
                             mid_l,stg_y+2,std::max(80,mid_r-mid_l),stg_h-6,10,gold,true,rtl,true,false);

            const int pb_w=inner_w-6,pb_fill=std::max(2,(pb_w*static_cast<int>(ssel.progress_pct))/100);
            const int pb_fx=rtl ? (inner_x+3+pb_w-pb_fill) : (inner_x+3);
            fill(renderer,inner_x+3,stg_y+stg_h-3,pb_w,2,SDL_Color{18,36,48,255});
            fill(renderer,pb_fx,stg_y+stg_h-3,pb_fill,2,ssel.completed ? SDL_Color{96,224,158,255} : gold);
        }

        struct QuickStatusItem {
            std::wstring_view label;
            std::wstring_view value;
            bool hi;
        };
        QuickStatusItem qitems[5]{
            {classic_ct2_pick(match.language,L"DIFFICULTY",L"\u0627\u0644\u0635\u0639\u0648\u0628\u0629",L"\u96E3\u6613\u5EA6"),tdec.difficulty_pill,tdec.rebirth_active},
            {classic_ct2_pick(match.language,L"STAGE / SLOT",L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 / \u0627\u0644\u062D\u0641\u0638",L"\u9032\u884C / \u4FDD\u5B58"),tdec.stage_slot_pill,tdec_in.has_password_slot},
            {classic_ct2_pick(match.language,L"LANGUAGE",L"\u0627\u0644\u0644\u063A\u0629",L"\u8A00\u8A9E"),tdec.language_pill,false},
            {classic_ct2_pick(match.language,L"AUDIO",L"\u0627\u0644\u0635\u0648\u062A",L"\u97F3\u58F0"),tdec.audio_source_pill,tdec_in.has_wav_audio_pack},
            {classic_ct2_pick(match.language,L"SHADERS",L"\u0627\u0644\u0645\u0638\u0647\u0631",L"\u30B7\u30A7\u30FC\u30C0\u30FC"),tdec.shader_count_pill,tdec_in.shader_count>0u},
        };
        if(rtl) {
            std::reverse(qitems,qitems+5);
        }
        const int gap=4;
        const int pill_w=(inner_w-gap*4)/5;
        for(std::size_t p=0u;p<5u;++p) {
            const auto& qi=qitems[p];
            const int px_card=inner_x+static_cast<int>(p)*(pill_w+gap);
            fill(renderer,px_card,prof_y,pill_w,prof_h,
                 qi.hi ? SDL_Color{42,34,18,255} : SDL_Color{18,46,62,255});
            outline(renderer,{px_card,prof_y,pill_w,prof_h},
                    qi.hi ? gold : SDL_Color{84,124,144,255});
            cache.draw_label(renderer,qi.label,"Label",px_card+3,prof_y+2,pill_w-6,13,9,
                             SDL_Color{178,212,204,255},false,rtl,true,false);
            cache.draw_label(renderer,qi.value,px_card+3,prof_y+14,pill_w-6,15,
                             qi.value.size()>12u ? 8 : 9,
                             qi.hi ? gold : paper,true,rtl,true,false);
        }

        cache.draw_label(renderer,classic_story_utf8_to_wide(shell.current_hint()),"Hint",inner_x,hint_y,inner_w,15,10,paper,false,rtl,false,false);

        draw_sdl_contextual_legend_strip(
            renderer,cache,match.language,
            inner_x,ctrl_y,inner_w,ctrl_h,ClassicContextualLegendContext::title,false,
            SDL_Color{24,78,62,255},gold,true);
        }
    }
    for(int ksi=0;ksi<2;++ksi) {
        int sx=0,sy=0,sw=0,sh=0;
        const ClassicKitShaderSwatchView* ksv_ptr=nullptr;
        if(ksi==0) {
            if(!match.extras.mod_browser().active())continue;
        }
        (void)ksi;
        break;
    }
    if(match.extras.mod_browser().active()) {
        const auto& mb=match.extras.mod_browser();
        const int bx=pitch.x+16,by=pitch.y+10,bw=pitch.w-32,bh=pitch.h-20;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},paper);
        const int ksw_w=std::min(248,std::max(170,(bw*44)/100));
        const int title_x=rtl ? (bx+14+ksw_w+8) : (bx+14);
        const int title_w=std::max(100,bw-28-ksw_w-8);
        const int ksw_x=rtl ? (bx+14) : (bx+bw-14-ksw_w);
        cache.draw_label(renderer,mb.title_text(match.language),"MOD PACK BROWSER",
                         title_x,by+8,title_w,22,16,gold,true,rtl,false,false);
        const std::uint8_t mb_stage=session.experience ? session.experience->opponent_stage : std::uint8_t{0};
        const std::uint8_t mb_away=static_cast<std::uint8_t>((static_cast<unsigned>(mb_stage)+3u)%classic_team_kit_count);
        const auto mb_swatch=build_classic_kit_shader_swatch_view(
            match.foundation,match.sprite_renderer ? &*match.sprite_renderer : nullptr,
            mb_away,match.extras.shader_label(match.language),match.language);
        {
            const ClassicKitShaderSwatchView& ksv=mb_swatch;
            const int sx=ksw_x,sy=by+7,sw=ksw_w,sh=22;
            const SDL_Color sbg=ksv.custom_glsl_active ? SDL_Color{18,52,66,255} : SDL_Color{20,40,54,255};
            const SDL_Color sbd=ksv.custom_glsl_active ? SDL_Color{110,235,168,255} : SDL_Color{82,120,140,255};
            fill(renderer,sx,sy,sw,sh,sbg);
            outline(renderer,{sx,sy,sw,sh},sbd);
            constexpr int box_s=12,gap_s=4;
            const int sq_y=sy+std::max(1,(sh-box_s)/2);
            const int h_x=ksv.right_to_left ? (sx+sw-6-box_s) : (sx+6);
            const int a_x=ksv.right_to_left ? (h_x-gap_s-box_s) : (h_x+box_s+gap_s);
            fill(renderer,h_x,sq_y,box_s,box_s,sdl_rgb(ksv.home_primary));
            fill(renderer,h_x+box_s/3,sq_y+1,std::max(2,box_s/3),box_s-2,sdl_rgb(ksv.home_secondary));
            outline(renderer,{h_x,sq_y,box_s,box_s},paper);
            fill(renderer,a_x,sq_y,box_s,box_s,sdl_rgb(ksv.away_primary));
            fill(renderer,a_x+box_s/3,sq_y+1,std::max(2,box_s/3),box_s-2,sdl_rgb(ksv.away_secondary));
            outline(renderer,{a_x,sq_y,box_s,box_s},paper);
            const int tx_s=ksv.right_to_left ? (sx+6) : (a_x+box_s+6);
            const int tw_s=std::max(40,sw-(box_s*2+gap_s+18));
            const std::wstring combined=ksv.kit_label+L" \u00B7 "+ksv.shader_badge;
            cache.draw_label(renderer,combined,
                             tx_s,sy+2,tw_s,sh-4,10,
                             ksv.custom_glsl_active ? SDL_Color{188,255,220,255} : gold,
                             true,ksv.right_to_left,true,false);
        }
        const std::string active_id=match.mod_manager.has_mod() ? match.mod_manager.manifest().pack_id : std::string{};
        const auto def_card=mb.classic_default_card(active_id,match.language);
        {
            const int dy=by+33,dh=24;
            fill(renderer,bx+16,dy,bw-32,dh,def_card.is_active ? SDL_Color{20,66,52,255} : SDL_Color{22,42,56,255});
            outline(renderer,{bx+16,dy,bw-32,dh},
                    def_card.is_active ? SDL_Color{96,214,152,255} : SDL_Color{72,96,112,255});
            constexpr int badge_w=126;
            const int badge_x=rtl ? (bx+20) : (bx+bw-20-badge_w);
            const int txt_x=rtl ? (badge_x+badge_w+8) : (bx+22);
            const int txt_w=std::max(80,bw-52-badge_w);
            fill(renderer,badge_x,dy+3,badge_w,dh-6,
                 def_card.is_active ? SDL_Color{24,96,72,255} : SDL_Color{30,54,70,255});
            outline(renderer,{badge_x,dy+3,badge_w,dh-6},
                    def_card.is_active ? SDL_Color{130,240,180,255} : SDL_Color{96,124,140,255});
            cache.draw_label(renderer,def_card.status_badge,"CLASSIC DEFAULTS",
                             badge_x+3,dy+4,badge_w-6,dh-8,10,
                             def_card.is_active ? SDL_Color{196,255,220,255} : SDL_Color{180,204,212,255},
                             true,rtl,true,false);
            cache.draw_label(renderer,def_card.title_line+L" \u00B7 "+def_card.meta_line,"Classic Defaults",
                             txt_x,dy+4,txt_w,dh-8,11,paper,def_card.is_active,rtl,false,false);
        }
        {
            const auto asummary=build_classic_mod_browser_audio_summary_view(
                match.audio_mixer,match.foundation,match.language);
            const int sy=by+60,sh=21,sgap=6;
            const int sw=(bw-32-sgap)/2;
            const int ax=rtl ? (bx+16+sw+sgap) : (bx+16);
            const int gx=rtl ? (bx+16) : (bx+16+sw+sgap);
            fill(renderer,ax,sy,sw,sh,
                 asummary.has_wav_pack ? SDL_Color{44,32,76,255} : SDL_Color{18,48,66,255});
            outline(renderer,{ax,sy,sw,sh},
                    asummary.has_wav_pack ? SDL_Color{186,154,242,255} : SDL_Color{96,184,220,255});
            cache.draw_label(renderer,asummary.audio_source_badge,
                             ax+6,sy+2,sw-12,sh-4,10,
                             asummary.has_wav_pack ? SDL_Color{228,210,255,255} : SDL_Color{188,236,255,255},
                             true,rtl,true,false);
            fill(renderer,gx,sy,sw,sh,
                 asummary.custom_shader_active ? SDL_Color{22,64,52,255} : SDL_Color{24,42,58,255});
            outline(renderer,{gx,sy,sw,sh},
                    asummary.custom_shader_active ? SDL_Color{110,235,168,255} : (asummary.original_locked ? gold : SDL_Color{88,124,144,255}));
            cache.draw_label(renderer,asummary.active_shader_badge,
                             gx+6,sy+2,sw-12,sh-4,10,
                             asummary.custom_shader_active ? SDL_Color{196,255,220,255} : (asummary.original_locked ? gold : SDL_Color{194,216,226,255}),
                             true,rtl,true,false);
        }
        const auto& entries=mb.entries();
        if(entries.empty()) {
            cache.draw_label(renderer,mb.empty_hint_text(match.language),"No mod packs found",
                             bx+20,by+108,bw-40,40,14,paper,false,rtl,true,true);
        } else {
            const std::size_t first=mb.cursor()>=3u ? std::min<std::size_t>(mb.cursor()-3u,entries.size()-1u) : 0u;
            const int row_h=49;
            for(std::size_t idx=first;idx<entries.size() && idx<first+4u;++idx) {
                const int ry=by+85+static_cast<int>(idx-first)*row_h;
                const auto card=mb.pack_card_view(idx,active_id,match.language);
                const auto inspect=build_classic_mod_pack_card_inspect_decor(entries[idx].pack_dir,match.language);
                const bool sel=card.selected;
                fill(renderer,bx+16,ry,bw-32,row_h-4,sel ? SDL_Color{34,74,94,255} : SDL_Color{22,46,62,255});
                outline(renderer,{bx+16,ry,bw-32,row_h-4},
                        sel ? gold : (card.is_active ? SDL_Color{96,214,152,255} : SDL_Color{68,94,110,255}));
                constexpr int badge_w=78;
                const int badge_x=rtl ? (bx+20) : (bx+bw-20-badge_w);
                const int tx=rtl ? (badge_x+badge_w+8) : (bx+22);
                const int tw=std::max(80,bw-52-badge_w);
                fill(renderer,badge_x,ry+3,badge_w,17,
                     card.is_active ? SDL_Color{22,88,64,255} : SDL_Color{28,54,72,255});
                outline(renderer,{badge_x,ry+3,badge_w,17},
                        card.is_active ? SDL_Color{110,235,168,255} : SDL_Color{96,124,140,255});
                cache.draw_label(renderer,card.status_badge,
                                 badge_x+3,ry+4,badge_w-6,15,9,
                                 card.is_active ? SDL_Color{188,255,214,255} : SDL_Color{185,208,214,255},
                                 true,rtl,true,false);
                const auto title_txt=classic_menu_item_text(card.title_line,sel,match.language);
                cache.draw_label(renderer,title_txt,entries[idx].pack_id,
                                 tx,ry+2,tw,15,11,sel ? gold : paper,sel || card.is_active,rtl,false,false);
                cache.draw_label(renderer,card.meta_line,
                                 tx,ry+15,tw,13,9,SDL_Color{178,214,196,255},false,rtl,false,false);
                std::wstring pill_labels[6]{};
                int pill_tones[6]{};
                int cap_count=0;
                const auto sp_badge=match.sp_runtime.describe_mod_pack(
                    entries[idx].pack_id,entries[idx].pack_dir.filename().string(),match.language);
                if(!sp_badge.badge_label.empty()){pill_labels[cap_count]=sp_badge.badge_label;pill_tones[cap_count++]=sp_badge.is_expansion ? 1 : 0;}
                if(!inspect.shader_count_badge.empty()){pill_labels[cap_count]=inspect.shader_count_badge;pill_tones[cap_count++]=1;}
                if(!inspect.audio_badge.empty()){pill_labels[cap_count]=inspect.audio_badge;pill_tones[cap_count++]=2;}
                for(const auto& b:card.capability_badges) {
                    if(cap_count>=6)break;
                    pill_labels[cap_count]=b;
                    pill_tones[cap_count++]=0;
                }
                if(cap_count>0) {
                    constexpr int cap_gap=4,cap_h=15;
                    const int cap_w=std::min(76,(bw-48-cap_gap*(cap_count-1))/cap_count);
                    for(int ci=0;ci<cap_count;++ci) {
                        const int px_cap=rtl
                            ? (bx+bw-22-cap_w-ci*(cap_w+cap_gap))
                            : (bx+22+ci*(cap_w+cap_gap));
                        const int tone=pill_tones[ci];
                        const SDL_Color pbg=(tone==1) ? SDL_Color{48,42,18,255}
                            : ((tone==2) ? SDL_Color{44,32,76,255} : SDL_Color{20,56,70,255});
                        const SDL_Color pbd=(tone==1) ? gold
                            : ((tone==2) ? SDL_Color{186,154,242,255} : SDL_Color{112,174,186,255});
                        const SDL_Color pfg=(tone==1) ? gold
                            : ((tone==2) ? SDL_Color{228,210,255,255} : SDL_Color{196,238,232,255});
                        fill(renderer,px_cap,ry+29,cap_w,cap_h,pbg);
                        outline(renderer,{px_cap,ry+29,cap_w,cap_h},pbd);
                        cache.draw_label(renderer,pill_labels[ci],"Cap",
                                         px_cap+2,ry+30,cap_w-4,cap_h-2,9,
                                         pfg,true,rtl,true,false);
                    }
                }
            }
        }
        const std::wstring mod_bar_msg=!mb.status_message().empty()
            ? mb.status_message()
            : match.sp_runtime.build_mod_browser_sp_subtitle(match.language);
        if(!mod_bar_msg.empty()) {
            cache.draw_label(renderer,mod_bar_msg,
                             bx+14,by+bh-42,bw-28,16,11,
                             !mb.status_message().empty() ? gold : SDL_Color{178,228,248,255},true,rtl,true,false);
        }
        const std::wstring nav_hint=match.sp_runtime.nav_back_hint(match.language);
        cache.draw_label(renderer,nav_hint,
                         bx+14,by+bh-22,bw-28,16,11,SDL_Color{187,212,198,255},false,rtl,true,false);
    }
    if(match.extras.save_browser().active()) {
        const auto& browser=match.extras.save_browser();
        const int bx=pitch.x+16,by=pitch.y+8,bw=pitch.w-32,bh=pitch.h-16;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},paper);
        const auto sb_stats=build_classic_save_browser_header_stats(browser.slots(),match.language);
        constexpr int mode_w=126,sum_w=134;
        const int badge_x=rtl ? (bx+14) : (bx+bw-14-mode_w);
        const int sum_x=rtl ? (badge_x+mode_w+6) : (badge_x-6-sum_w);
        const int title_x=rtl ? (sum_x+sum_w+8) : (bx+14);
        const int title_w=std::max(100,bw-28-mode_w-sum_w-14);
        cache.draw_label(renderer,browser.title_text(match.language),"Save Slots (1-8)",title_x,by+10,title_w,24,17,gold,true,rtl,false,false);
        const bool is_load=(browser.action()==ClassicSaveBrowserAction::load);
        fill(renderer,badge_x,by+10,mode_w,22,is_load ? SDL_Color{20,76,66,255} : SDL_Color{62,48,22,255});
        outline(renderer,{badge_x,by+10,mode_w,22},is_load ? SDL_Color{104,224,178,255} : gold);
        cache.draw_label(renderer,browser.mode_badge_text(match.language),
                         is_load ? "MODE: LOAD" : "MODE: SAVE",
                         badge_x+4,by+12,mode_w-8,18,12,is_load ? SDL_Color{198,255,228,255} : gold,true,rtl,true,false);
        fill(renderer,sum_x,by+10,sum_w,22,SDL_Color{22,46,64,255});
        outline(renderer,{sum_x,by+10,sum_w,22},sb_stats.corrupted_count>0u ? SDL_Color{236,112,104,255} : SDL_Color{96,164,196,255});
        cache.draw_label(renderer,sb_stats.summary_pill,
                         sum_x+4,by+12,sum_w-8,18,11,
                         sb_stats.corrupted_count>0u ? SDL_Color{255,198,194,255} : SDL_Color{188,232,244,255},true,rtl,true,false);
        int list_top=by+32;
        if(!match.extras.has_save_directory() && !browser.preview_samples_active()) {
            fill(renderer,bx+14,list_top,bw-28,20,SDL_Color{78,36,34,255});
            cache.draw_label(renderer,browser.no_save_dir_hint(match.language),"Pass --save-dir PATH",
                             bx+18,list_top+2,bw-36,16,11,gold,true,rtl,true,false);
            list_top+=23;
        }
        const int bottom_reserved=browser.status_message().empty() ? 29 : 46;
        const int avail_h=(by+bh-bottom_reserved)-list_top;
        const int row_step=std::max(25,avail_h/8);
        const int row_h=row_step-3;
        const auto sb_decor=build_classic_save_browser_decor_view(is_load,match.language);
        const auto& slots_arr=browser.slots();
        for(std::size_t idx=0;idx<ClassicSaveBrowserOverlay::kSlotCount;++idx) {
            const int ry=list_top+static_cast<int>(idx)*row_step;
            const auto card=browser.slot_card_view(idx,match.mod_manager.has_mod(),match.language);
            const bool sel=card.selected;
            const bool del_arm=browser.delete_confirm_active_at(idx);
            const SDL_Color row_bg=del_arm
                ? SDL_Color{86,26,34,255}
                : (sel ? SDL_Color{34,74,98,255}
                       : (card.has_error ? SDL_Color{48,22,28,255} : (card.occupied ? SDL_Color{20,52,66,255} : SDL_Color{16,32,44,255})));
            fill(renderer,bx+14,ry,bw-28,row_h,row_bg);
            outline(renderer,{bx+14,ry,bw-28,row_h},
                    del_arm ? SDL_Color{246,118,108,255} : (sel ? gold : (card.has_error ? SDL_Color{216,96,92,255} : (card.occupied ? SDL_Color{72,112,128,255} : SDL_Color{44,64,76,255}))));
            if(sel) {
                fill(renderer,rtl ? (bx+bw-14-3) : (bx+14),ry,3,row_h,del_arm ? SDL_Color{246,118,108,255} : gold);
            }
            constexpr int slot_w=28,stat_w=88,score_w=46,mod_w=40,pad=4;
            const int sx=rtl ? (bx+bw-18-slot_w) : (bx+18);
            fill(renderer,sx,ry+2,slot_w,row_h-4,
                 sel ? gold : (card.has_error ? SDL_Color{104,34,40,255} : (card.occupied ? SDL_Color{30,82,102,255} : SDL_Color{24,38,48,255})));
            if(sel) {
                outline(renderer,{bx+14,ry,bw-28,row_h},gold);
            }
            cache.draw_label(renderer,card.slot_badge,
                             sx+2,ry+5,slot_w-4,row_h-10,11,
                             sel ? ink : (card.occupied ? paper : SDL_Color{150,170,166,255}),true,false,true,false);
            int trail_x=rtl ? (bx+18) : (bx+bw-18-stat_w);
            const SDL_Color st_bg=card.has_error
                ? SDL_Color{108,32,36,255}
                : (card.occupied ? SDL_Color{20,82,58,255} : SDL_Color{24,38,48,255});
            const SDL_Color st_bd=card.has_error
                ? SDL_Color{236,112,104,255}
                : (card.occupied ? SDL_Color{104,224,158,255} : SDL_Color{84,104,116,255});
            const SDL_Color st_fg=card.has_error
                ? SDL_Color{255,214,210,255}
                : (card.occupied ? SDL_Color{224,255,236,255} : SDL_Color{166,184,180,255});
            fill(renderer,trail_x,ry+4,stat_w,row_h-8,st_bg);
            outline(renderer,{trail_x,ry+4,stat_w,row_h-8},st_bd);
            cache.draw_label(renderer,card.status_pill,
                             trail_x+2,ry+6,stat_w-4,row_h-12,10,
                             st_fg,true,rtl,true,false);
            int inner_left=rtl ? (trail_x+stat_w+pad) : (sx+slot_w+pad);
            int inner_right=rtl ? (sx-pad) : (trail_x-pad);
            if(card.occupied) {
                const int sc_x=rtl ? inner_left : (inner_right-score_w);
                fill(renderer,sc_x,ry+4,score_w,row_h-8,SDL_Color{16,38,52,255});
                outline(renderer,{sc_x,ry+4,score_w,row_h-8},card.has_error ? SDL_Color{160,84,84,255} : gold);
                cache.draw_label(renderer,card.score_pill,
                                 sc_x+2,ry+6,score_w-4,row_h-12,11,gold,true,false,true,false);
                if(rtl)inner_left=sc_x+score_w+pad;
                else inner_right=sc_x-pad;
                if(card.mod_active && !card.mod_pill.empty()) {
                    const int mx=rtl ? inner_left : (inner_right-mod_w);
                    fill(renderer,mx,ry+5,mod_w,row_h-10,SDL_Color{64,46,96,255});
                    outline(renderer,{mx,ry+5,mod_w,row_h-10},SDL_Color{186,154,242,255});
                    cache.draw_label(renderer,card.mod_pill,"MOD",
                                     mx+2,ry+7,mod_w-4,row_h-14,9,SDL_Color{224,204,255,255},true,rtl,true,false);
                    if(rtl)inner_left=mx+mod_w+pad;
                    else inner_right=mx-pad;
                }
            }
            const int tw=std::max(60,inner_right-inner_left);
            const int line_h=std::max(11,(row_h-6)/2);
            cache.draw_label(renderer,card.stage_cup_text,"Stage Cup",
                             inner_left+2,ry+1,tw-4,line_h,11,
                             card.has_error ? SDL_Color{255,198,194,255} : (sel ? gold : (card.occupied ? paper : SDL_Color{155,175,168,255})),
                             sel || card.occupied,rtl,false,false);
            cache.draw_label(renderer,card.meta_line,"Half Clock Diff",
                             inner_left+2,ry+1+line_h,tw-4,line_h,10,
                             card.has_error ? SDL_Color{232,164,160,255} : SDL_Color{168,204,196,255},false,rtl,false,false);
            const std::uint8_t prog_pct=classic_save_slot_campaign_progress_pct(
                card.occupied,card.has_error,slots_arr[idx].match_stage);
            if(prog_pct>0u && tw>24) {
                const int pb_w=tw-6;
                const int pb_fill=std::max(2,(pb_w*static_cast<int>(prog_pct))/100);
                const int pb_x=inner_left+3;
                const int pb_fx=rtl ? (pb_x+pb_w-pb_fill) : pb_x;
                fill(renderer,pb_x,ry+row_h-3,pb_w,2,SDL_Color{18,40,52,255});
                fill(renderer,pb_fx,ry+row_h-3,pb_fill,2,sel ? gold : SDL_Color{96,214,158,255});
            }
        }
        if(!browser.status_message().empty()) {
            const SDL_Color msg_col=browser.delete_confirm_armed()
                ? SDL_Color{255,188,128,255}
                : SDL_Color{168,232,184,255};
            cache.draw_label(renderer,browser.status_message(),"Status",bx+14,by+bh-44,bw-28,17,12,msg_col,true,rtl,true,false);
        }
        draw_sdl_contextual_legend_strip(
            renderer,cache,match.language,
            bx+14,by+bh-25,bw-28,20,ClassicContextualLegendContext::save_browser,is_load,
            SDL_Color{24,78,62,255},gold,true);
    }
    if(match.password_ui.mode!=ClassicPasswordOverlayMode::hidden) {
        std::optional<std::string> current_ascii;
        if(match.password_ui.has_encoded_password) {
            current_ascii=format_classic_original_password_symbols(match.password_ui.encoded_symbols);
        } else if(match.password_content && match.content.data && match.content.data->classic_progression) {
            const auto syms=encode_classic_campaign_original_password(
                match.campaign_continue,*match.content.data->classic_progression,*match.password_content,
                std::array<std::uint8_t,2>{0u,0u});
            current_ascii=format_classic_original_password_symbols(syms);
        }
        std::optional<std::string_view> cur_view;
        if(current_ascii)cur_view=*current_ascii;
        const bool is_display=(match.password_ui.mode==ClassicPasswordOverlayMode::display);
        const auto& src_syms=is_display ? match.password_ui.encoded_symbols : match.password_ui.keyboard.symbols;
        const bool touched=is_display || match.password_ui.entry_touched;
        const auto* pwd_ptr=match.password_content ? &(*match.password_content) : nullptr;
        const bool apply_err=match.password_ui.last_apply_accepted.has_value() && !(*match.password_ui.last_apply_accepted);
        std::optional<std::uint8_t> resumed_stg;
        if(match.password_ui.last_apply_accepted.has_value() && *match.password_ui.last_apply_accepted &&
           match.campaign_continue.campaign.current_stage<34u) {
            resumed_stg=match.campaign_continue.campaign.current_stage;
        }
        const auto view=classic_build_password_overlay_view(
            pwd_ptr,cur_view,&src_syms,touched,{},
            is_display ? 0u : static_cast<std::size_t>(match.password_ui.keyboard.caret),
            apply_err,resumed_stg,match.language);

        std::optional<std::uint8_t> target_stg=resumed_stg;
        if(!target_stg && view.validity==ClassicPasswordValidityKind::valid &&
           pwd_ptr!=nullptr && touched && src_syms.size()==18u) {
            try {
                const auto dec=decode_classic_original_password(
                    std::vector<std::uint8_t>(src_syms.begin(),src_syms.end()),*pwd_ptr);
                if(dec && dec->stage26<34u)target_stg=dec->stage26;
            } catch(const std::exception&) {
            }
        }
        const auto ptone=(view.validity==ClassicPasswordValidityKind::valid)
            ? ClassicPasswordModalTone::valid
            : ((view.validity==ClassicPasswordValidityKind::invalid)
                ? ClassicPasswordModalTone::invalid : ClassicPasswordModalTone::neutral);
        const auto pdecor=build_classic_password_modal_decor_view(
            ptone,view.filled_count,view.has_provider,target_stg,match.language);

        const int bx=pitch.x+8,by=pitch.y+4,bw=pitch.w-16,bh=pitch.h-8;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},SDL_Color{64,104,124,255});

        cache.draw_label(renderer,view.title,"ORIGINAL NES PASSWORD",bx+14,by+4,bw-28,19,13,gold,true,rtl,true,false);

        if(!view.current_password_line.empty()) {
            cache.draw_label(renderer,view.current_header,"Campaign Code",bx+16,by+23,bw-32,16,9,
                             SDL_Color{187,212,198,255},false,rtl,false,false);
            fill(renderer,bx+16,by+39,bw-32,20,SDL_Color{26,50,66,255});
            outline(renderer,{bx+16,by+39,bw-32,20},paper);
            cache.draw_label(renderer,view.current_password_line,current_ascii.value_or(""),
                             bx+20,by+41,bw-40,16,12,gold,true,false,true,false);
        } else {
            fill(renderer,bx+16,by+26,bw-32,32,SDL_Color{20,38,52,255});
            outline(renderer,{bx+16,by+26,bw-32,32},SDL_Color{84,124,144,255});
            cache.draw_label(renderer,view.missing_provider_hint,"Supply CMJPWD01",
                             bx+22,by+30,bw-44,24,10,SDL_Color{187,212,198,255},false,rtl,true,true);
        }

        const int cnt_w=60;
        const int cnt_x=rtl ? (bx+16) : (bx+bw-16-cnt_w);
        const int hdr_x=rtl ? (bx+16+cnt_w+8) : (bx+16);
        const int hdr_w=bw-32-cnt_w-8;
        cache.draw_label(renderer,view.entry_header,"18-Symbol Password Slot Strip:",hdr_x,by+62,hdr_w,15,10,paper,true,rtl,false,false);
        fill(renderer,cnt_x,by+61,cnt_w,17,SDL_Color{24,58,76,255});
        outline(renderer,{cnt_x,by+61,cnt_w,17},gold);
        cache.draw_label(renderer,view.counter_badge,"18/18",cnt_x+2,by+62,cnt_w-4,15,10,gold,true,false,true,false);

        const int grp_gap=6,cell_gap=2;
        const int cell_w=std::max(24,(bw-24-15*cell_gap-2*grp_gap)/18);
        const int strip_w=18*cell_w+15*cell_gap+2*grp_gap;
        const int strip_x=bx+(bw-strip_w)/2;
        const int grp_w=6*cell_w+5*cell_gap;
        for(std::size_t g=0u;g<3u;++g) {
            const int gx=strip_x+static_cast<int>(g)*(grp_w+grp_gap);
            cache.draw_label(renderer,pdecor.group_labels[g],
                             gx,by+79,grp_w,12,8,SDL_Color{146,184,198,255},true,false,true,false);
        }
        const int strip_y=by+92,cell_h=44;
        for(std::size_t i=0u;i<18u;++i) {
            const auto& cell=view.slots[i];
            const int grp=static_cast<int>(i/6u);
            const int cx=strip_x+static_cast<int>(i)*(cell_w+cell_gap)+grp*grp_gap;
            const SDL_Color bg=cell.active ? SDL_Color{52,58,34,255}
                : (cell.occupied ? SDL_Color{24,56,74,255} : SDL_Color{16,32,44,255});
            const SDL_Color bd=cell.active ? gold
                : (cell.occupied ? SDL_Color{96,176,196,255} : SDL_Color{62,88,104,255});
            fill(renderer,cx,strip_y,cell_w,cell_h,bg);
            outline(renderer,{cx,strip_y,cell_w,cell_h},bd);
            const std::wstring idx_s=std::to_wstring(i+1u);
            cache.draw_label(renderer,idx_s,cx+1,strip_y+1,cell_w-2,10,7,
                             SDL_Color{136,166,180,255},false,false,true,false);
            cache.draw_label(renderer,cell.glyph,cx+1,strip_y+11,cell_w-2,18,12,
                             cell.active ? gold : paper,true,false,true,false);
            cache.draw_label(renderer,cell.code_text,cx+1,strip_y+29,cell_w-2,13,8,
                             cell.active ? gold : SDL_Color{165,204,210,255},false,false,true,false);
        }

        const int card_x=bx+16,card_w=bw-32,card_h=94;
        const int card_y=by+143;
        SDL_Color st_bg{20,44,60,255},st_bd{84,132,156,255},bdg_bg{28,62,84,255},bdg_fg=gold;
        if(view.validity==ClassicPasswordValidityKind::valid) {
            st_bg={18,64,44,255};st_bd={96,224,152,255};bdg_bg={26,92,62,255};bdg_fg={190,255,212,255};
        } else if(view.validity==ClassicPasswordValidityKind::invalid) {
            st_bg={78,24,28,255};st_bd={240,108,104,255};bdg_bg={118,34,40,255};bdg_fg={255,198,196,255};
        }
        fill(renderer,card_x,card_y,card_w,card_h,st_bg);
        outline(renderer,{card_x,card_y,card_w,card_h},st_bd);
        fill(renderer,rtl ? (card_x+card_w-5) : card_x,card_y,5,card_h,st_bd);

        constexpr int bdg_w=88,prv_w=164;
        const int bdg_x=rtl ? (card_x+card_w-12-bdg_w) : (card_x+12);
        const int prv_x=rtl ? (bdg_x-8-prv_w) : (bdg_x+bdg_w+8);
        fill(renderer,bdg_x,card_y+8,bdg_w,22,bdg_bg);
        outline(renderer,{bdg_x,card_y+8,bdg_w,22},st_bd);
        cache.draw_label(renderer,view.status_badge,
                         bdg_x+3,card_y+10,bdg_w-6,18,10,bdg_fg,true,rtl,true,false);
        fill(renderer,prv_x,card_y+8,prv_w,22,SDL_Color{16,38,52,255});
        outline(renderer,{prv_x,card_y+8,prv_w,22},st_bd);
        cache.draw_label(renderer,pdecor.stage_preview_badge,
                         prv_x+4,card_y+10,prv_w-8,18,10,bdg_fg,true,rtl,true,false);
        cache.draw_label(renderer,view.status_detail,"Status",card_x+12,card_y+35,card_w-24,52,11,paper,true,rtl,false,true);

        const int ctrl_y=by+bh-25;
        const int gp_y=ctrl_y-19;
        cache.draw_label(renderer,view.gamepad_hint,"D-Pad L/R Slot | U/D Symbol | A Apply | B/X Close",
                         bx+12,gp_y,bw-24,16,9,gold,true,rtl,true,false);
        draw_sdl_contextual_legend_strip(
            renderer,cache,match.language,
            bx+14,ctrl_y,bw-28,20,ClassicContextualLegendContext::password,false,
            SDL_Color{24,78,62,255},gold,true);
    }
    return draw_sdl_replay_and_pause_modals(
        renderer,width,match,paused,message,cache,state,rtl,rebirth_fx,pitch,ct2_viewport_active);
}

bool draw_sdl_replay_and_pause_modals(
    SDL_Renderer* renderer,int width,const Match& match,bool paused,const std::string& message,
    ClassicSdlRenderCache& cache,const MatchRuntimeState& state,bool rtl,bool rebirth_fx,
    const SDL_Rect& pitch,bool ct2_viewport_active) {
    const auto& session=state.session;
    const auto& field=session.current.field;
    if(match.extras.replay_theater().active()) {
        const auto& rt=match.extras.replay_theater();
        const auto tl=rt.build_timeline_view(match.language);
        const auto rdecor=build_classic_replay_theater_hud_decor_view(
            tl.current_frame,tl.total_frames,tl.progress_pct,tl.playing,
            match.foundation,match.foundation.original_rules_locked(),match.language);
        const auto rsd=build_classic_replay_scrubber_decor_view(
            tl.current_frame,tl.total_frames,tl.playing,tl.speed_badge,match.language);
        const int bx=pitch.x+14,bw=pitch.w-28,bh=186,by=pitch.y+pitch.h-bh-10;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},paper);
        fill(renderer,rtl ? (bx+bw-3) : bx,by,3,bh,gold);
        constexpr int pp_w=108,spd_w=112,gap_h=6;
        const int title_x=rtl ? (bx+14+pp_w+gap_h+spd_w+gap_h) : (bx+14);
        const int title_w=std::max(100,bw-28-pp_w-spd_w-gap_h*2);
        const int pp_x=rtl ? (bx+14+spd_w+gap_h) : (bx+bw-14-pp_w-gap_h-spd_w);
        const int spd_x=rtl ? (bx+14) : (bx+bw-14-spd_w);
        cache.draw_label(renderer,rt.title_text(match.language),"REPLAY THEATER (F11)",
                         title_x,by+8,title_w,22,15,gold,true,rtl,true,false);
        const SDL_Color pp_bg=tl.playing ? SDL_Color{20,76,54,255} : SDL_Color{68,52,24,255};
        const SDL_Color pp_bd=tl.playing ? SDL_Color{96,214,152,255} : gold;
        const SDL_Color pp_fg=tl.playing ? SDL_Color{196,255,214,255} : gold;
        fill(renderer,pp_x,by+8,pp_w,22,pp_bg);
        outline(renderer,{pp_x,by+8,pp_w,22},pp_bd);
        if(tl.playing) {
            const int ix=rtl ? (pp_x+pp_w-13) : (pp_x+7),iy=by+14;
            SDL_SetRenderDrawColor(renderer,pp_fg.r,pp_fg.g,pp_fg.b,255);
            for(int k=0;k<6;++k) {
                const int lx=rtl ? (ix-k) : (ix+k);
                SDL_RenderDrawLine(renderer,lx,iy+k/2,lx,iy+10-k/2);
            }
        } else {
            const int ix=rtl ? (pp_x+pp_w-15) : (pp_x+7),iy=by+14;
            fill(renderer,ix,iy,3,10,pp_fg);
            fill(renderer,ix+5,iy,3,10,pp_fg);
        }
        cache.draw_label(renderer,rsd.playback_status_pill,tl.playing ? "Playing" : "Paused",
                         rtl ? (pp_x+4) : (pp_x+18),by+10,pp_w-22,18,10,pp_fg,true,rtl,true,false);
        fill(renderer,spd_x,by+8,spd_w,22,SDL_Color{28,62,82,255});
        outline(renderer,{spd_x,by+8,spd_w,22},gold);
        const std::wstring rate_lbl=rt.localized_rate_label(match.language);
        cache.draw_label(renderer,rate_lbl,
                         spd_x+4,by+10,spd_w-8,18,11,gold,true,rtl,true,false);
        {
            constexpr int fc_w=138;
            const int fc_x=rtl ? (bx+14) : (bx+bw-14-fc_w);
            const int sl_x=rtl ? (bx+14+fc_w+8) : (bx+14);
            const int sl_w=std::max(120,bw-28-fc_w-8);
            cache.draw_label(renderer,rt.status_line_text(match.language),"Frame",
                             sl_x,by+34,sl_w,18,12,paper,true,rtl,false,false);
            fill(renderer,fc_x,by+33,fc_w,18,SDL_Color{18,46,64,255});
            outline(renderer,{fc_x,by+33,fc_w,18},SDL_Color{96,178,214,255});
            cache.draw_label(renderer,rsd.frame_counter_pill,
                             fc_x+4,by+34,fc_w-8,16,10,SDL_Color{198,242,255,255},true,rtl,true,false);
        }
        if(!rdecor.fx_pin_badge.empty()) {
            constexpr int fx_w=108;
            const int fx_x=rtl ? (bx+14) : (bx+bw-14-fx_w);
            const int meta_x=rtl ? (fx_x+8+fx_w) : (bx+14);
            const int meta_w=std::max(100,bw-28-fx_w-8);
            cache.draw_label(renderer,rt.clip_meta_line_text(match.language,match.extras.audio_settings().auto_replay_on_goal),
                             "Clip Meta",meta_x,by+54,meta_w,18,11,SDL_Color{154,224,238,255},true,rtl,true,false);
            fill(renderer,fx_x,by+53,fx_w,19,SDL_Color{20,52,66,255});
            outline(renderer,{fx_x,by+53,fx_w,19},SDL_Color{96,224,248,255});
            cache.draw_label(renderer,rdecor.fx_pin_badge,
                             fx_x+4,by+54,fx_w-8,17,10,SDL_Color{168,242,255,255},true,rtl,true,false);
        } else {
            cache.draw_label(renderer,rt.clip_meta_line_text(match.language,match.extras.audio_settings().auto_replay_on_goal),
                             "Clip Meta",bx+14,by+54,bw-28,18,11,SDL_Color{154,224,238,255},true,rtl,true,false);
        }
        {
            constexpr int end_w=38;
            const int row_y=by+76;
            const int left_end_x=bx+14;
            const int bar_x=left_end_x+end_w+6;
            const int right_end_x=bx+bw-14-end_w;
            const int bar_w=std::max(60,right_end_x-6-bar_x);
            const int bar_y=row_y+3,bar_h=15;
            cache.draw_label(renderer,rtl ? tl.range_end_label : tl.range_start_label,"0",
                             left_end_x,row_y+2,end_w,16,11,SDL_Color{187,212,198,255},true,false,true,false);
            cache.draw_label(renderer,rtl ? tl.range_start_label : tl.range_end_label,"N",
                             right_end_x,row_y+2,end_w,16,11,SDL_Color{187,212,198,255},true,false,true,false);
            fill(renderer,bar_x,bar_y,bar_w,bar_h,SDL_Color{14,30,42,255});
            if(rdecor.total_steps>2u && rdecor.total_steps<=32u) {
                for(std::uint32_t s=1u;s+1u<rdecor.total_steps;++s) {
                    const int sx_off=(bar_w*static_cast<int>(s))/static_cast<int>(rdecor.total_steps-1u);
                    const int sx=rtl ? (bar_x+bar_w-sx_off) : (bar_x+sx_off);
                    fill(renderer,sx,bar_y+3,1,bar_h-6,SDL_Color{48,76,94,255});
                }
            }
            const int fw=(bar_w*static_cast<int>(tl.progress_pct))/100;
            if(fw>0) {
                const int fx=rtl ? (bar_x+bar_w-fw) : bar_x;
                fill(renderer,fx,bar_y,fw,bar_h,tl.playing ? SDL_Color{72,214,148,255} : SDL_Color{84,192,232,255});
                const int tip_w=std::min(4,fw);
                const int tip_x=rtl ? fx : (fx+fw-tip_w);
                fill(renderer,tip_x,bar_y,tip_w,bar_h,gold);
            }
            for(const auto& tk:tl.bookmark_ticks) {
                const int off=static_cast<int>(tk.ratio*static_cast<double>(std::max(1,bar_w-4)));
                const int tx=rtl ? (bar_x+bar_w-2-off) : (bar_x+1+off);
                const SDL_Color tc=(tk.kind==agy::ReplayBookmarkKind::goal) ? gold
                    : ((tk.kind==agy::ReplayBookmarkKind::halftime || tk.kind==agy::ReplayBookmarkKind::full_time)
                        ? SDL_Color{120,214,240,255} : SDL_Color{180,206,218,255});
                fill(renderer,tx,bar_y+1,2,bar_h-2,tc);
            }
            outline(renderer,{bar_x,bar_y,bar_w,bar_h},tl.playing ? SDL_Color{96,214,152,255} : gold);
            for(const auto& pin:build_classic_replay_fx_pins(match.foundation,true)) {
                const int off=static_cast<int>(pin.ratio*static_cast<double>(std::max(1,bar_w-6)));
                const int px_pin=rtl ? (bar_x+bar_w-4-off) : (bar_x+1+off);
                const SDL_Color pcol=(pin.kind==ClassicReplayFxPinKind::goal_or_boss)
                    ? gold : SDL_Color{96,224,248,255};
                fill(renderer,px_pin,bar_y-3,3,3,pcol);
                fill(renderer,px_pin+1,bar_y,1,bar_h-1,pcol);
            }
        }
        {
            constexpr int stp_w=122;
            const int stp_x=rtl ? (bx+bw-14-stp_w) : (bx+14);
            const int det_x=rtl ? (bx+14) : (stp_x+stp_w+8);
            const int det_w=std::max(100,bw-28-stp_w-8);
            fill(renderer,stp_x,by+99,stp_w,20,SDL_Color{22,52,68,255});
            outline(renderer,{stp_x,by+99,stp_w,20},SDL_Color{96,214,152,255});
            cache.draw_label(renderer,rdecor.step_counter_badge,
                             stp_x+3,by+101,stp_w-6,16,10,SDL_Color{188,250,216,255},true,rtl,true,false);
            cache.draw_label(renderer,rt.frame_detail_text(match.language),"Detail",
                             det_x,by+100,det_w,18,11,SDL_Color{187,212,198,255},false,rtl,true,false);
        }
        if(!rt.status_message().empty()) {
            cache.draw_label(renderer,rt.status_message(),"Status",
                             bx+14,by+123,bw-28,18,11,gold,true,rtl,true,false);
        } else {
            const auto ch_line=build_classic_choreo_replay_telemetry_line(
                match.duel_cutin.resolved_choreo(),
                match.duel_cutin.choreo_bridge().current_tick(),
                match.language);
            cache.draw_label(renderer,ch_line,
                             bx+14,by+123,bw-28,18,11,SDL_Color{154,224,238,255},true,rtl,true,false);
        }
        draw_sdl_contextual_legend_strip(
            renderer,cache,match.language,
            bx+14,by+bh-29,bw-28,20,ClassicContextualLegendContext::replay_theater,false,
            SDL_Color{22,68,54,255},gold,false);
    }
    if(match.extras.keybind_help().active()) {
        const auto& help=match.extras.keybind_help();
        const auto fdecor=build_classic_f1_controls_card_decor_view(
            match.foundation.original_rules_locked(),help.listening(),match.language);
        const auto sdecor=build_classic_settings_controls_decor_view(
            match.audio_mixer,match.extras.shader_label(match.language),
            match.extras.difficulty_badge(match.language),!match.foundation.original_rules_locked(),match.language);
        const int bx=pitch.x+16,by=pitch.y+10,bw=pitch.w-32,bh=pitch.h-20;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},paper);
        fill(renderer,sdecor.active_edge_on_right ? (bx+bw-4) : (bx+1),by+4,3,std::max(8,bh-8),gold);
        {
            constexpr int lp_w=88,dp_w=96;
            const int lp_x=rtl ? (bx+bw-12-lp_w) : (bx+12);
            const int dp_x=rtl ? (bx+12) : (bx+bw-12-dp_w);
            const int ttl_x=bx+12+dp_w+6;
            const int ttl_w=std::max(100,bw-24-lp_w-dp_w-12);
            fill(renderer,lp_x,by+6,lp_w,17,SDL_Color{22,52,72,255});
            outline(renderer,{lp_x,by+6,lp_w,17},SDL_Color{96,178,214,255});
            cache.draw_label(renderer,sdecor.language_pill,
                             lp_x+3,by+7,lp_w-6,15,9,SDL_Color{188,234,252,255},true,rtl,true,false);
            cache.draw_label(renderer,help.title_text(match.language),"KEYBIND & REBIND (F1)",
                             ttl_x,by+6,ttl_w,18,13,gold,true,rtl,true,false);
            fill(renderer,dp_x,by+6,dp_w,17,sdecor.rebirth_unlocked ? SDL_Color{22,74,56,255} : SDL_Color{28,54,72,255});
            outline(renderer,{dp_x,by+6,dp_w,17},sdecor.rebirth_unlocked ? gold : SDL_Color{96,158,186,255});
            cache.draw_label(renderer,sdecor.difficulty_pill,
                             dp_x+3,by+7,dp_w-6,15,9,sdecor.rebirth_unlocked ? gold : paper,true,rtl,true,false);
        }

        const int s1_x=bx+12,s1_y=by+26,s1_w=bw-24,s1_h=136;
        fill(renderer,s1_x,s1_y,s1_w,s1_h,SDL_Color{16,36,50,255});
        outline(renderer,{s1_x,s1_y,s1_w,s1_h},SDL_Color{78,138,168,255});
        constexpr int rb_w=146,win_w=82;
        const int s1_tx=rtl ? (s1_x+8+rb_w+6+win_w+8) : (s1_x+8);
        const int s1_tw=std::max(80,s1_w-16-rb_w-win_w-14);
        const int rb_x=rtl ? (s1_x+8) : (s1_x+s1_w-8-rb_w);
        const int win_x=rtl ? (rb_x+rb_w+6) : (rb_x-win_w-6);
        cache.draw_label(renderer,fdecor.field_section_title,"Field & Menu",
                         s1_tx,s1_y+2,s1_tw,15,10,gold,true,rtl,false,false);
        const auto win_lbl=help.rows_window_label(match.language);
        fill(renderer,win_x,s1_y+2,win_w,15,SDL_Color{22,48,66,255});
        outline(renderer,{win_x,s1_y+2,win_w,15},SDL_Color{84,152,184,255});
        cache.draw_label(renderer,win_lbl,
                         win_x+3,s1_y+3,win_w-6,13,8,SDL_Color{188,234,252,255},true,rtl,true,false);
        fill(renderer,rb_x,s1_y+2,rb_w,15,help.listening() ? SDL_Color{96,52,28,255} : SDL_Color{24,56,74,255});
        outline(renderer,{rb_x,s1_y+2,rb_w,15},help.listening() ? SDL_Color{255,220,120,255} : SDL_Color{96,178,208,255});
        cache.draw_label(renderer,fdecor.rebind_badge,
                         rb_x+3,s1_y+3,rb_w-6,13,8,help.listening() ? SDL_Color{255,224,132,255} : SDL_Color{188,234,252,255},
                         true,rtl,true,false);

        const auto rows=help.build_rows(&match.input_map,&match.extras.custom_keybinds(),match.language);
        const std::size_t first_row=std::min<std::size_t>(
            help.scroll_offset(),
            rows.size()>ClassicKeybindHelpOverlay::kVisibleRowCount
                ? rows.size()-ClassicKeybindHelpOverlay::kVisibleRowCount : std::size_t{0u});
        const int row_h=19,key_w=114,pad_w=86;
        for(std::size_t slot=0;slot<ClassicKeybindHelpOverlay::kVisibleRowCount && (first_row+slot)<rows.size();++slot) {
            const std::size_t idx=first_row+slot;
            const int ry=s1_y+19+static_cast<int>(slot)*row_h;
            const int kx=rtl ? (s1_x+s1_w-8-key_w) : (s1_x+8);
            const int px=rtl ? (kx-4-pad_w) : (kx+key_w+4);
            const int ax=rtl ? (s1_x+8) : (px+pad_w+8);
            const int aw=std::max(80,s1_w-16-key_w-pad_w-12);
            const bool sel=rows[idx].selected;
            const bool wait_key=sel && help.listening();
            const SDL_Color kfill=wait_key ? SDL_Color{96,52,28,255} : (sel ? SDL_Color{44,88,112,255} : SDL_Color{28,60,82,255});
            const SDL_Color kfg=wait_key ? SDL_Color{255,220,120,255} : gold;
            fill(renderer,kx,ry+1,key_w,row_h-3,kfill);
            fill(renderer,kx+1,ry+row_h-3,key_w-2,1,SDL_Color{12,24,34,255});
            outline(renderer,{kx,ry+1,key_w,row_h-3},kfg);
            cache.draw_label(renderer,rows[idx].key_label,"Key",kx+4,ry+2,key_w-8,row_h-5,9,kfg,true,false,true,false);
            fill(renderer,px,ry+1,pad_w,row_h-3,SDL_Color{22,72,62,255});
            outline(renderer,{px,ry+1,pad_w,row_h-3},SDL_Color{130,214,178,255});
            cache.draw_label(renderer,rows[idx].gamepad_label,"Pad",px+3,ry+2,pad_w-6,row_h-5,9,
                             SDL_Color{185,240,214,255},true,rtl,true,false);
            const auto act_txt=sel ? classic_menu_item_text(rows[idx].action_label,true,match.language) : rows[idx].action_label;
            cache.draw_label(renderer,act_txt,"Action",ax,ry+2,aw,row_h-5,10,sel ? kfg : paper,sel,rtl,false,false);
        }
        {
            constexpr int sec_gap=8;
            const int sec_y=by+165,sec_h=104,sec_w=(bw-24-sec_gap)/2;
            const int hud_x=rtl ? (bx+12+sec_w+sec_gap) : (bx+12);
            const int reb_x=rtl ? (bx+12) : (bx+12+sec_w+sec_gap);
            for(int si=0;si<2;++si) {
                const int sx=si==0 ? hud_x : reb_x;
                const ClassicF1SectionView& sec=si==0 ? fdecor.match_hud_section : fdecor.rebirth_debug_section;
                const bool is_reb=(sec.tone==ClassicF1SectionTone::rebirth_debug);
                const SDL_Color sbd=is_reb ? (fdecor.original_locked ? SDL_Color{110,124,138,255} : gold)
                    : SDL_Color{96,214,152,255};
                const SDL_Color sfg=is_reb ? (fdecor.original_locked ? SDL_Color{178,196,208,255} : gold)
                    : SDL_Color{178,248,214,255};
                fill(renderer,sx,sec_y,sec_w,sec_h,SDL_Color{16,36,50,255});
                outline(renderer,{sx,sec_y,sec_w,sec_h},sbd);
                fill(renderer,sx+1,sec_y+1,sec_w-2,17,is_reb ? SDL_Color{42,38,20,255} : SDL_Color{18,58,48,255});
                cache.draw_label(renderer,sec.title,
                                 sx+6,sec_y+2,sec_w-12,15,10,sfg,true,rtl,true,false);
                constexpr int kc_w=64,erow_h=16;
                for(std::size_t r=0u;r<sec.entries.size();++r) {
                    const auto& e=sec.entries[r];
                    const int ey=sec_y+21+static_cast<int>(r)*erow_h;
                    const int ekx=rtl ? (sx+sec_w-6-kc_w) : (sx+6);
                    const int eax=rtl ? (sx+6) : (ekx+kc_w+6);
                    const int eaw=std::max(40,sec_w-12-kc_w-6);
                    const SDL_Color kbd=e.highlighted ? gold : SDL_Color{88,154,186,255};
                    const SDL_Color kbg=e.highlighted ? SDL_Color{54,48,22,255} : SDL_Color{24,52,70,255};
                    fill(renderer,ekx,ey+1,kc_w,erow_h-2,kbg);
                    outline(renderer,{ekx,ey+1,kc_w,erow_h-2},kbd);
                    cache.draw_label(renderer,e.keycap,
                                     ekx+2,ey+1,kc_w-4,erow_h-2,8,e.highlighted ? gold : SDL_Color{216,242,255,255},
                                     true,false,true,false);
                    cache.draw_label(renderer,e.action,
                                     eax,ey+1,eaw,erow_h-2,9,e.highlighted ? gold : paper,e.highlighted,rtl,false,false);
                }
            }
        }
        {
            const auto pads=help.gamepad_strip_pills(match.language);
            const int sy=by+271,sh=17,sbx=bx+12,sbw=bw-24;
            constexpr int sgap=5;
            const int pw=(sbw-sgap*4)/5;
            for(std::size_t col=0;col<5u;++col) {
                const int px_pill=sbx+static_cast<int>(col)*(pw+sgap);
                fill(renderer,px_pill,sy,pw,sh,SDL_Color{18,54,48,255});
                outline(renderer,{px_pill,sy,pw,sh},SDL_Color{96,214,152,255});
                cache.draw_label(renderer,pads[col],
                                 px_pill+3,sy+1,pw-6,sh-2,9,SDL_Color{185,240,214,255},true,rtl,true,false);
            }
        }
        if(!help.status_message().empty()) {
            const SDL_Color st_col=help.status_is_error() ? SDL_Color{255,136,118,255} : gold;
            cache.draw_label(renderer,help.status_message(),"Status",bx+14,by+289,bw-28,13,9,st_col,true,rtl,true,false);
        }
        {
            const int fy=by+bh-22,fh=18,fx=bx+12,fw=bw-24;
            constexpr int fgap=5;
            const int fpw=(fw-fgap*3)/4;
            for(std::size_t col=0u;col<4u;++col) {
                const auto& fp=sdecor.controls_footer_actions[col];
                const int px_f=fx+static_cast<int>(col)*(fpw+fgap);
                const SDL_Color fbg=fp.highlight ? SDL_Color{22,74,56,255} : SDL_Color{22,46,64,255};
                const SDL_Color fbd=fp.highlight ? gold : SDL_Color{82,126,150,255};
                const SDL_Color ffg=fp.highlight ? gold : paper;
                fill(renderer,px_f,fy,fpw,fh,fbg);
                outline(renderer,{px_f,fy,fpw,fh},fbd);
                cache.draw_label(renderer,fp.full_text,
                                 px_f+3,fy+1,fpw-6,fh-2,9,ffg,true,rtl,true,false);
            }
        }
    }
    if(match.extras.stats_drawer().active()) {
        const auto snap=match.extras.stats_drawer().build_snapshot(state,match.stats,match.flow,match.language);
        const auto xp_sd=match.extras.build_xp_progression_card(
            state,match.flow,match.content,match.language,match.mod_manager.name_overrides(match.language));
        const int bx=pitch.x+16,by=pitch.y+10,bw=pitch.w-32,bh=pitch.h-20;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},paper);
        cache.draw_label(renderer,snap.title,"MATCH STATS & CAMPAIGN (F12)",
                         bx+14,by+6,bw-28,18,13,gold,true,rtl,true,false);
        cache.draw_label(renderer,snap.campaign_line,"Stage Campaign",
                         bx+16,by+24,bw-32,14,10,paper,true,rtl,true,false);
        {
            const int xbar_x=bx+18,xbar_y=by+39,xbar_w=bw-36,xbar_h=6;
            fill(renderer,xbar_x,xbar_y,xbar_w,xbar_h,SDL_Color{16,38,52,255});
            const int xfw=(xbar_w*static_cast<int>(xp_sd.progress_pct))/100;
            if(xfw>0) {
                const int xfx=rtl ? (xbar_x+xbar_w-xfw) : xbar_x;
                fill(renderer,xfx,xbar_y,xfw,xbar_h,SDL_Color{72,216,148,255});
                fill(renderer,rtl ? xfx : (xfx+xfw-std::min(3,xfw)),xbar_y,std::min(3,xfw),xbar_h,gold);
            }
            outline(renderer,{xbar_x,xbar_y,xbar_w,xbar_h},SDL_Color{88,168,142,255});
        }
        const int col_w=104;
        const int hx=rtl ? (bx+bw-18-col_w) : (bx+18);
        const int ax=rtl ? (bx+18) : (bx+bw-18-col_w);
        const int mid_x=bx+18+col_w+6;
        const int mid_w=bw-36-col_w*2-12;
        cache.draw_label(renderer,snap.home_header,"HOME",hx,by+47,col_w,14,10,SDL_Color{122,208,248,255},true,rtl,true,false);
        cache.draw_label(renderer,snap.away_header,"AWAY",ax,by+47,col_w,14,10,SDL_Color{255,156,144,255},true,rtl,true,false);
        const std::string avg_s=std::to_string(snap.home_avg_stamina)+" vs "+std::to_string(snap.away_avg_stamina);
        cache.draw_label(renderer,std::wstring(avg_s.begin(),avg_s.end()),avg_s,
                         mid_x,by+47,mid_w,14,10,paper,false,false,true,false);
        {
            const int sy=by+62,sbh=5;
            const int hsw=(col_w*static_cast<int>(snap.home_stamina_pct))/100;
            const int asw=(col_w*static_cast<int>(snap.away_stamina_pct))/100;
            fill(renderer,hx,sy,col_w,sbh,SDL_Color{24,44,58,255});
            fill(renderer,rtl ? (hx+col_w-hsw) : hx,sy,hsw,sbh,SDL_Color{84,196,154,255});
            outline(renderer,{hx,sy,col_w,sbh},gold);
            fill(renderer,ax,sy,col_w,sbh,SDL_Color{24,44,58,255});
            fill(renderer,rtl ? (ax+col_w-asw) : ax,sy,asw,sbh,SDL_Color{224,112,96,255});
            outline(renderer,{ax,sy,col_w,sbh},gold);
        }
        const int row_h=16;
        for(std::size_t idx=0;idx<snap.rows.size() && idx<6u;++idx) {
            const int ry=by+70+static_cast<int>(idx)*row_h;
            fill(renderer,bx+16,ry,bw-32,row_h-1,SDL_Color{22,48,64,255});
            const int bar_y=ry+row_h-5;
            const int bar_w=bw-40;
            const int h_bw=(bar_w*static_cast<int>(snap.rows[idx].home_pct))/100;
            if(rtl) {
                fill(renderer,bx+20,bar_y,bar_w-h_bw,4,SDL_Color{218,108,94,255});
                fill(renderer,bx+20+(bar_w-h_bw),bar_y,h_bw,4,SDL_Color{92,196,240,255});
            } else {
                fill(renderer,bx+20,bar_y,h_bw,4,SDL_Color{92,196,240,255});
                fill(renderer,bx+20+h_bw,bar_y,bar_w-h_bw,4,SDL_Color{218,108,94,255});
            }
            fill(renderer,bx+20+bar_w/2,bar_y-1,1,6,gold);
            cache.draw_label(renderer,snap.rows[idx].home_val,
                             hx,ry,col_w,11,9,SDL_Color{142,218,255,255},true,false,true,false);
            cache.draw_label(renderer,snap.rows[idx].label,"Stat",
                             mid_x,ry,mid_w,11,9,paper,false,rtl,true,false);
            cache.draw_label(renderer,snap.rows[idx].away_val,
                             ax,ry,col_w,11,9,SDL_Color{255,168,156,255},true,false,true,false);
        }
        {
            const std::uint8_t h_slot=field.ball_owner<11u ? field.ball_owner : std::uint8_t{10u};
            const std::uint8_t a_slot=(field.ball_owner>=11u && field.ball_owner<22u) ? field.ball_owner : std::uint8_t{20u};
            const auto cmp=match.extras.build_match_player_compare(
                state,match.content,h_slot,false,nullptr,a_slot,match.language,
                match.mod_manager.name_overrides(match.language));
            const int cy=by+166,ch=126;
            fill(renderer,bx+16,cy,bw-32,ch,SDL_Color{18,40,54,255});
            outline(renderer,{bx+16,cy,bw-32,ch},gold);
            const int c_col=124;
            const int clx=bx+22,crx=bx+bw-22-c_col;
            const int cmx=bx+22+c_col+6,cmw=bw-44-c_col*2-12;
            cache.draw_label(renderer,cmp.display_left.name+L" ("+cmp.display_left.lv_label+L")","Left",
                             clx,cy+4,c_col,17,11,
                             cmp.display_left.is_home ? SDL_Color{142,218,255,255} : SDL_Color{255,168,156,255},true,rtl,true,false);
            cache.draw_label(renderer,cmp.title,"PLAYER COMPARISON",cmx,cy+4,cmw,17,11,gold,true,rtl,true,false);
            cache.draw_label(renderer,cmp.display_right.name+L" ("+cmp.display_right.lv_label+L")","Right",
                             crx,cy+4,c_col,17,11,
                             cmp.display_right.is_home ? SDL_Color{142,218,255,255} : SDL_Color{255,168,156,255},true,rtl,true,false);
            fill(renderer,bx+22,cy+23,bw-44,1,SDL_Color{72,96,112,255});
            for(std::size_t r=0;r<5u;++r) {
                const int ry=cy+26+static_cast<int>(r)*19;
                const auto& row=cmp.rows[r];
                const SDL_Color dcol=row.delta_sign>0
                    ? SDL_Color{110,235,168,255}
                    : (row.delta_sign<0 ? SDL_Color{246,128,112,255} : SDL_Color{187,212,198,255});
                cache.draw_label(renderer,row.left_val_text,
                                 clx,ry,c_col,16,11,paper,true,false,true,false);
                cache.draw_label(renderer,row.label,"Stat",
                                 cmx-20,ry,cmw-14,16,10,SDL_Color{187,212,198,255},false,rtl,true,false);
                cache.draw_label(renderer,row.delta_text,
                                 cmx+cmw-30,ry,58,16,11,dcol,true,false,true,false);
                cache.draw_label(renderer,row.right_val_text,
                                 crx,ry,c_col,16,11,paper,true,false,true,false);
            }
        }
        cache.draw_label(renderer,snap.controls_hint,"F12 / Esc Close | F2 Lang",
                         bx+14,by+bh-22,bw-28,16,10,SDL_Color{187,212,198,255},false,rtl,true,false);
    }
    if(match.extras.settings_card().active()) {
        const auto& scard=match.extras.settings_card();
        const auto sdecor=build_classic_settings_controls_decor_view(
            match.audio_mixer,match.extras.shader_label(match.language),
            match.extras.difficulty_badge(match.language),!match.foundation.original_rules_locked(),match.language);
        const int bx=pitch.x+16,by=pitch.y+8,bw=pitch.w-32,bh=pitch.h-16;
        fill(renderer,bx,by,bw,bh,ink);
        outline(renderer,{bx,by,bw,bh},gold);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},paper);
        fill(renderer,sdecor.active_edge_on_right ? (bx+bw-4) : (bx+1),by+4,3,std::max(8,bh-8),gold);
        if(match.settings_page==1u) {
            {
                constexpr int pg_w=102,lp_w=80;
                const int pg_x=rtl ? (bx+bw-12-pg_w) : (bx+12);
                const int lp_x=rtl ? (bx+12) : (bx+bw-12-lp_w);
                const int ttl_x=bx+12+pg_w+6;
                const int ttl_w=std::max(100,bw-24-pg_w-lp_w-12);
                fill(renderer,pg_x,by+6,pg_w,18,SDL_Color{22,74,56,255});
                outline(renderer,{pg_x,by+6,pg_w,18},gold);
                cache.draw_label(renderer,
                    classic_ct2_pick(match.language,L"2/2 CT2 & ROM",L"2/2 \u0631\u0633\u0648\u0645 \u0648ROM",L"2/2 CT2\u753B\u50CF"),
                    "2/2 CT2 & ROM",pg_x+3,by+7,pg_w-6,16,9,gold,true,rtl,true,false);
                cache.draw_label(renderer,
                    classic_ct2_pick(match.language,L"CT2 GRAPHICS, TEXTURE PACK & .NES ROM",
                              L"\u0631\u0633\u0648\u0645 CT2 \u0648\u062D\u0632\u0645\u0629 \u0627\u0644\u0623\u0646\u0633\u062C\u0629 \u0648\u0645\u0644\u0641 .NES",
                              L"CT2\u753B\u50CF\u30FB\u30C6\u30AF\u30B9\u30C1\u30E3\u30FB.NES ROM"),
                    "CT2 GRAPHICS",ttl_x,by+6,ttl_w,20,12,gold,true,rtl,true,false);
                fill(renderer,lp_x,by+6,lp_w,18,SDL_Color{22,52,72,255});
                outline(renderer,{lp_x,by+6,lp_w,18},SDL_Color{96,178,214,255});
                cache.draw_label(renderer,sdecor.language_pill,
                                 lp_x+3,by+7,lp_w-6,16,9,SDL_Color{188,234,252,255},true,rtl,true,false);
            }
            const int row_h=34,val_w=246;
            std::wstring val;
            for(std::size_t idx=0u;idx<4u;++idx) {
                const int ry=by+36+static_cast<int>(idx)*row_h;
                const bool sel=(match.settings_gfx_cursor==idx);
                fill(renderer,bx+16,ry+1,bw-32,row_h-4,sel ? SDL_Color{36,74,94,255} : SDL_Color{22,48,64,255});
                if(sel) {
                    outline(renderer,{bx+16,ry+1,bw-32,row_h-4},gold);
                    fill(renderer,rtl ? (bx+bw-19) : (bx+17),ry+2,2,row_h-6,gold);
                }
                const int vx=rtl ? (bx+20) : (bx+bw-20-val_w);
                const int lx=rtl ? (vx+val_w+10) : (bx+24);
                const int lw=bw-48-val_w-10;
                std::wstring_view rlbl;
                val.clear();
                if(idx==0u) {
                    rlbl=classic_ct2_pick(match.language,L"Default Live View (F8)",L"\u0627\u0644\u0639\u0631\u0636 \u0627\u0644\u0627\u0641\u062A\u0631\u0627\u0636\u064A (F8)",L"\u8D77\u52D5\u6642\u306E\u8868\u793A (F8)");
                    val=match.user_config.ct2_split_view_default
                        ? classic_ct2_pick(match.language,L"CT2 Split View",L"\u0639\u0631\u0636 CT2 \u0627\u0644\u0645\u0642\u0633\u0651\u0645",L"CT2\u5206\u5272\u8868\u793A")
                        : classic_ct2_pick(match.language,L"Top-Down Pitch",L"\u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u0639\u0644\u0648\u064A",L"\u4FEF\u77B0\u30D4\u30C3\u30C1");
                } else if(idx==1u) {
                    rlbl=classic_ct2_pick(match.language,L"Local Texture Pack",L"\u062D\u0632\u0645\u0629 \u0627\u0644\u0631\u0633\u0648\u0645 \u0627\u0644\u0645\u062D\u0644\u064A\u0629",L"\u30C6\u30AF\u30B9\u30C1\u30E3\u30D1\u30C3\u30AF");
                    if(match.user_config.texture_pack_path && !match.user_config.texture_pack_path->empty()) {
                        append_wide_from_utf8_lossy(val,compact_ct2_display_path(*match.user_config.texture_pack_path));
                    } else if(match.local_graphics_sources.has_texture_pack()) {
                        val=L"AUTO: ";
                        append_wide_from_utf8_lossy(val,compact_ct2_display_path(match.local_graphics_sources.texture_pack_dir.filename().u8string()));
                    } else {
                        val=classic_ct2_pick(match.language,L"None (Crisp Built-In)",L"\u0644\u0627 \u064A\u0648\u062C\u062F (\u0631\u0633\u0648\u0645 \u0645\u062F\u0645\u062C\u0629)",L"\u306A\u3057 (\u5185\u8535\u753B\u50CF)");
                    }
                } else if(idx==2u) {
                    rlbl=classic_ct2_pick(match.language,L"Local .NES / CHR ROM",L"\u0645\u0644\u0641 .NES / CHR \u0627\u0644\u0645\u062D\u0644\u064A",L"\u30ED\u30FC\u30AB\u30EB .NES / CHR ROM");
                    if(match.user_config.chr_rom_path && !match.user_config.chr_rom_path->empty()) {
                        append_wide_from_utf8_lossy(val,compact_ct2_display_path(*match.user_config.chr_rom_path));
                    } else if(match.local_graphics_sources.has_chr_rom()) {
                        val=L"AUTO: ";
                        append_wide_from_utf8_lossy(val,compact_ct2_display_path(match.local_graphics_sources.chr_rom_path.filename().u8string()));
                    } else {
                        val=classic_ct2_pick(match.language,L"None (Zero-ROM Safe)",L"\u0628\u062F\u0648\u0646 ROM (\u0648\u0636\u0639 \u0622\u0645\u0646)",L"\u306A\u3057 (ROM\u4E0D\u8981)");
                    }
                } else {
                    rlbl=classic_ct2_pick(match.language,L"Reset Graphics & View",L"\u0625\u0639\u0627\u062F\u0629 \u0636\u0628\u0637 \u0627\u0644\u0631\u0633\u0648\u0645 \u0648\u0627\u0644\u0639\u0631\u0636",L"\u753B\u50CF\u8A2D\u5B9A\u3092\u81EA\u52D5\u306B\u623B\u3059");
                    val=classic_ct2_pick(match.language,L"Auto-Discover",L"\u0627\u0643\u062A\u0634\u0627\u0641 \u062A\u0644\u0642\u0627\u0626\u064A",L"\u81EA\u52D5\u691C\u51FA\u3078");
                }
                cache.draw_label(renderer,classic_menu_item_text(rlbl,sel,match.language),"GfxSetting",lx,ry+5,lw,row_h-12,11,sel ? gold : paper,sel,rtl,false,false);
                fill(renderer,vx,ry+4,val_w,row_h-10,sel ? SDL_Color{24,52,70,255} : SDL_Color{18,40,56,255});
                outline(renderer,{vx,ry+4,val_w,row_h-10},sel ? gold : SDL_Color{110,196,164,255});
                cache.draw_label(renderer,val,vx+5,ry+6,val_w-10,row_h-14,10,
                                 sel ? gold : SDL_Color{220,248,232,255},true,rtl,true,false);
            }
            const int info_y=by+176,info_h=94;
            fill(renderer,bx+16,info_y,bw-32,info_h,SDL_Color{16,38,52,255});
            outline(renderer,{bx+16,info_y,bw-32,info_h},SDL_Color{96,178,214,255});
            val.assign(classic_ct2_pick(match.language,L"Config: ",L"\u0645\u0644\u0641 \u0627\u0644\u0625\u0639\u062F\u0627\u062F: ",L"\u8A2D\u5B9A: "));
            if(match.user_config_path.empty())val+=L"classic_user_config.json";
            else append_wide_from_utf8_lossy(val,match.user_config_path.u8string());
            cache.draw_label(renderer,val,bx+24,info_y+6,bw-48,16,9,SDL_Color{188,228,242,255},false,rtl,true,false);
            val.assign(classic_ct2_pick(match.language,L"Active Pack: ",L"\u0627\u0644\u062D\u0632\u0645\u0629 \u0627\u0644\u0646\u0634\u0637\u0629: ",L"\u6709\u52B9\u30D1\u30C3\u30AF: "));
            if(match.local_graphics_sources.has_texture_pack())append_wide_from_utf8_lossy(val,match.local_graphics_sources.texture_pack_dir.u8string());
            else val+=L"-";
            cache.draw_label(renderer,val,bx+24,info_y+26,bw-48,16,9,SDL_Color{188,248,216,255},false,rtl,true,false);
            val.assign(classic_ct2_pick(match.language,L"Active ROM: ",L"\u0627\u0644\u0631\u0648\u0645 \u0627\u0644\u0646\u0634\u0637: ",L"\u6709\u52B9ROM: "));
            if(match.local_graphics_sources.has_chr_rom())append_wide_from_utf8_lossy(val,match.local_graphics_sources.chr_rom_path.u8string());
            else val+=L"-";
            cache.draw_label(renderer,val,bx+24,info_y+46,bw-48,16,9,SDL_Color{232,226,184,255},false,rtl,true,false);
            val.assign(classic_ct2_pick(match.language,L"Loaded Sprites: ",L"\u0627\u0644\u0631\u0633\u0648\u0645 \u0627\u0644\u0645\u062D\u0645\u0651\u0644\u0629: ",L"\u8AAD\u8FBC\u30B9\u30D7\u30E9\u30A4\u30C8: "));
            val+=std::to_wstring(match.sprite_renderer ? match.sprite_renderer->external_sprite_count() : 0u);
            val+=classic_ct2_pick(match.language,L"  |  CHR Tiles: ",L"  |  \u0628\u0644\u0627\u0637\u0627\u062A CHR: ",L"  |  CHR\u30BF\u30A4\u30EB: ");
            val+=std::to_wstring(match.sprite_renderer ? match.sprite_renderer->chr_tile_count() : 0u);
            cache.draw_label(renderer,val,bx+24,info_y+68,bw-48,18,10,gold,true,rtl,true,false);
            if(!scard.status_message().empty()) {
                cache.draw_label(renderer,scard.status_message(),"Status",bx+14,by+278,bw-28,16,10,
                                 SDL_Color{168,232,184,255},true,rtl,true,false);
            }
            {
                const int fy=by+bh-26,fh=19,fx=bx+16,fw=bw-32;
                constexpr int fgap=6;
                const int fpw=(fw-fgap*3)/4;
                const std::wstring_view ftexts[4]={
                    classic_ct2_pick(match.language,L"Tab: 1/2 Audio",L"Tab: 1/2 \u0627\u0644\u0635\u0648\u062A",L"Tab: 1/2 \u97F3\u58F0"),
                    classic_ct2_pick(match.language,L"Enter: Pick/Edit",L"Enter: \u0627\u062E\u062A\u064A\u0627\u0631",L"Enter: \u9078\u629E"),
                    classic_ct2_pick(match.language,L"Del: Clear",L"Del: \u0645\u0633\u062D",L"Del: \u30AF\u30EA\u30A2"),
                    classic_ct2_pick(match.language,L"Esc: Back",L"Esc: \u0631\u062C\u0648\u0639",L"Esc: \u623B\u308B")
                };
                for(std::size_t col=0u;col<4u;++col) {
                    const int px_f=fx+static_cast<int>(col)*(fpw+fgap);
                    const bool hi=(col==1u);
                    fill(renderer,px_f,fy,fpw,fh,hi ? SDL_Color{22,74,56,255} : SDL_Color{22,46,64,255});
                    outline(renderer,{px_f,fy,fpw,fh},hi ? gold : SDL_Color{82,126,150,255});
                    cache.draw_label(renderer,ftexts[col],
                                     px_f+3,fy+1,fpw-6,fh-2,9,hi ? gold : paper,true,rtl,true,false);
                }
            }
        } else {
        {
            constexpr int as_w=96,lp_w=80;
            const int as_x=rtl ? (bx+bw-12-as_w) : (bx+12);
            const int lp_x=rtl ? (bx+12) : (bx+bw-12-lp_w);
            const int ttl_x=bx+12+as_w+6;
            const int ttl_w=std::max(100,bw-24-as_w-lp_w-12);
            fill(renderer,as_x,by+6,as_w,18,sdecor.is_wav_pack ? SDL_Color{48,36,84,255} : SDL_Color{20,56,74,255});
            outline(renderer,{as_x,by+6,as_w,18},sdecor.is_wav_pack ? SDL_Color{186,154,242,255} : SDL_Color{96,214,152,255});
            cache.draw_label(renderer,sdecor.audio_source_pill,
                             as_x+3,by+7,as_w-6,16,9,gold,true,rtl,true,false);
            cache.draw_label(renderer,scard.title_text(match.language),"AUDIO & CLASSIC SETTINGS",
                             ttl_x,by+6,ttl_w,20,14,gold,true,rtl,true,false);
            fill(renderer,lp_x,by+6,lp_w,18,SDL_Color{22,52,72,255});
            outline(renderer,{lp_x,by+6,lp_w,18},SDL_Color{96,178,214,255});
            cache.draw_label(renderer,sdecor.language_pill,
                             lp_x+3,by+7,lp_w-6,16,9,SDL_Color{188,234,252,255},true,rtl,true,false);
        }
        const auto rows=scard.build_rows(match.extras,match.audio_mixer,match.language);
        const auto mdecor=build_classic_audio_settings_mixer_decor(
            match.audio_mixer,match.host_audio,match.language);
        const int row_h=21,val_w=182;
        for(std::size_t idx=0;idx<rows.size() && idx<ClassicSettingsOverlay::kRowCount;++idx) {
            const int ry=by+32+static_cast<int>(idx)*row_h;
            const bool sel=rows[idx].selected;
            fill(renderer,bx+16,ry+1,bw-32,row_h-2,sel ? SDL_Color{36,74,94,255} : SDL_Color{22,48,64,255});
            if(sel) {
                outline(renderer,{bx+16,ry+1,bw-32,row_h-2},gold);
                fill(renderer,rtl ? (bx+bw-19) : (bx+17),ry+2,2,row_h-4,gold);
            }
            const int vx=rtl ? (bx+20) : (bx+bw-20-val_w);
            const int lx=rtl ? (vx+val_w+10) : (bx+24);
            const int lw=bw-48-val_w-10;
            const auto ltxt=classic_menu_item_text(rows[idx].label,sel,match.language);
            cache.draw_label(renderer,ltxt,"Setting",lx,ry+2,lw,row_h-4,11,sel ? gold : paper,sel,rtl,false,false);
            const bool is_mute_row=(idx==2u);
            const SDL_Color box_bg=(is_mute_row && mdecor.muted)
                ? SDL_Color{88,28,34,255}
                : (sel ? SDL_Color{24,52,70,255} : SDL_Color{18,40,56,255});
            const SDL_Color box_bd=(is_mute_row && mdecor.muted)
                ? SDL_Color{240,120,112,255}
                : (sel ? gold : SDL_Color{110,196,164,255});
            fill(renderer,vx,ry+2,val_w,row_h-4,box_bg);
            if(idx==0u || idx==1u) {
                const int pct=static_cast<int>(idx==0u ? mdecor.bgm_pct : mdecor.sfx_pct);
                const int inner_w=val_w-4;
                const int fill_w=(inner_w*pct)/100;
                if(fill_w>0) {
                    const int fx=rtl ? (vx+2+inner_w-fill_w) : (vx+2);
                    const SDL_Color bar_col=mdecor.muted
                        ? SDL_Color{90,104,116,255}
                        : (idx==0u ? SDL_Color{38,142,102,255} : SDL_Color{48,136,168,255});
                    fill(renderer,fx,ry+3,fill_w,row_h-6,bar_col);
                    const int thumb_x=rtl ? fx : std::min(vx+val_w-4,fx+fill_w-2);
                    fill(renderer,thumb_x,ry+3,2,row_h-6,sel ? gold : SDL_Color{202,248,224,255});
                }
            }
            outline(renderer,{vx,ry+2,val_w,row_h-4},box_bd);
            const std::wstring& row_val=(idx==0u) ? sdecor.bgm_pct_badge
                : (idx==1u ? sdecor.sfx_pct_badge : rows[idx].value);
            cache.draw_label(renderer,row_val,"Value",vx+4,ry+2,val_w-8,row_h-4,11,
                             (is_mute_row && mdecor.muted) ? SDL_Color{255,214,208,255} : (sel ? gold : SDL_Color{220,248,232,255}),
                             true,rtl,true,false);
        }
        {
            const auto apill=match.extras.build_audio_status_pill(match.audio_mixer,match.language);
            const int badge_y=by+206;
            fill(renderer,bx+16,badge_y,bw-32,22,apill.muted ? SDL_Color{92,28,32,255} : SDL_Color{22,52,66,255});
            outline(renderer,{bx+16,badge_y,bw-32,22},apill.muted ? gold : SDL_Color{96,214,152,255});
            cache.draw_label(renderer,apill.settings_mix_summary,"Audio Mix",bx+22,badge_y+3,bw-44,16,11,
                             apill.muted ? gold : SDL_Color{185,240,214,255},true,rtl,true,false);

            const int strip_y=by+232,duck_w=172,gap_w=8;
            const int eng_w=std::max(140,bw-32-duck_w-gap_w);
            const int eng_x=rtl ? (bx+16+duck_w+gap_w) : (bx+16);
            const int dk_x=rtl ? (bx+16) : (eng_x+eng_w+gap_w);
            fill(renderer,eng_x,strip_y,eng_w,24,mdecor.pack_override ? SDL_Color{48,36,84,255} : SDL_Color{20,48,64,255});
            outline(renderer,{eng_x,strip_y,eng_w,24},mdecor.pack_override ? SDL_Color{186,154,242,255} : SDL_Color{96,178,214,255});
            cache.draw_label(renderer,mdecor.engine_badge,"4-Ch Synth",eng_x+6,strip_y+4,eng_w-12,16,10,
                             mdecor.pack_override ? SDL_Color{224,208,255,255} : SDL_Color{188,234,252,255},true,rtl,true,false);

            fill(renderer,dk_x,strip_y,duck_w,24,SDL_Color{18,40,56,255});
            const int dk_fill_w=std::max(2,((duck_w-6)*static_cast<int>(mdecor.duck_level_pct))/100);
            const int dk_fx=rtl ? (dk_x+3+(duck_w-6)-dk_fill_w) : (dk_x+3);
            fill(renderer,dk_x+3,strip_y+18,duck_w-6,4,SDL_Color{14,28,38,255});
            fill(renderer,dk_fx,strip_y+18,dk_fill_w,4,mdecor.duck_active ? gold : SDL_Color{96,214,158,255});
            outline(renderer,{dk_x,strip_y,duck_w,24},mdecor.duck_active ? gold : SDL_Color{96,178,196,255});
            cache.draw_label(renderer,mdecor.duck_badge,"Duck",dk_x+4,strip_y+2,duck_w-8,15,10,
                             mdecor.duck_active ? gold : SDL_Color{194,242,216,255},true,rtl,true,false);
        }
        {
            const int meta_y=by+260,meta_h=18,gap_m=8;
            const int mw=(bw-32-gap_m)/2;
            const int sh_x=rtl ? (bx+16+mw+gap_m) : (bx+16);
            const int df_x=rtl ? (bx+16) : (bx+16+mw+gap_m);
            fill(renderer,sh_x,meta_y,mw,meta_h,SDL_Color{20,46,64,255});
            outline(renderer,{sh_x,meta_y,mw,meta_h},SDL_Color{96,214,255,255});
            cache.draw_label(renderer,sdecor.shader_pill,
                             sh_x+4,meta_y+1,mw-8,meta_h-2,9,SDL_Color{188,236,255,255},true,rtl,true,false);
            fill(renderer,df_x,meta_y,mw,meta_h,sdecor.rebirth_unlocked ? SDL_Color{22,74,56,255} : SDL_Color{24,48,64,255});
            outline(renderer,{df_x,meta_y,mw,meta_h},sdecor.rebirth_unlocked ? gold : SDL_Color{96,158,186,255});
            cache.draw_label(renderer,sdecor.difficulty_pill,
                             df_x+4,meta_y+1,mw-8,meta_h-2,9,sdecor.rebirth_unlocked ? gold : paper,true,rtl,true,false);
        }
        if(!scard.status_message().empty()) {
            cache.draw_label(renderer,scard.status_message(),"Status",bx+14,by+281,bw-28,15,10,
                             SDL_Color{168,232,184,255},true,rtl,true,false);
        } else {
            const auto page_hint=classic_ct2_pick(match.language,
                L"[Tab] Page 2/2: CT2 Graphics, Texture Pack & .NES ROM",
                L"[Tab] \u0635\u0641\u062D\u0629 2/2: \u0631\u0633\u0648\u0645 CT2 \u0648\u062D\u0632\u0645\u0629 \u0627\u0644\u0623\u0646\u0633\u062C\u0629 \u0648ROM",
                L"[Tab] 2/2: CT2\u753B\u50CF\u30FB\u30C6\u30AF\u30B9\u30C1\u30E3\u30FBROM");
            cache.draw_label(renderer,page_hint,bx+14,by+281,bw-28,15,9,
                             SDL_Color{168,214,232,255},true,rtl,true,false);
        }
        {
            const int fy=by+bh-26,fh=19,fx=bx+16,fw=bw-32;
            constexpr int fgap=6;
            const int fpw=(fw-fgap*3)/4;
            for(std::size_t col=0u;col<4u;++col) {
                const auto& fp=sdecor.settings_footer_actions[col];
                const int px_f=fx+static_cast<int>(col)*(fpw+fgap);
                const SDL_Color fbg=fp.danger_or_mute ? SDL_Color{118,32,36,255}
                    : (fp.highlight ? SDL_Color{22,74,56,255} : SDL_Color{22,46,64,255});
                const SDL_Color fbd=(fp.highlight || fp.danger_or_mute) ? gold : SDL_Color{82,126,150,255};
                const SDL_Color ffg=(fp.highlight || fp.danger_or_mute) ? gold : paper;
                fill(renderer,px_f,fy,fpw,fh,fbg);
                outline(renderer,{px_f,fy,fpw,fh},fbd);
                cache.draw_label(renderer,fp.full_text,
                                 px_f+3,fy+1,fpw-6,fh-2,9,ffg,true,rtl,true,false);
            }
        }
        }
    }
    if(const auto etoast=match.extras.build_event_toast_view(state,match.flow,match.language);
       etoast.active && !match.extras.is_rewinding() && !match.extras.save_browser().active() &&
       !match.extras.mod_browser().active() && !match.extras.keybind_help().active() &&
       !match.extras.settings_card().active() && !match.extras.stats_drawer().active() &&
       !match.extras.preview_subs() && !match.extras.preview_tactics() && !match.extras.preview_lineup() &&
       !match.extras.preview_action_menu() && !match.extras.preview_pk_shootout() &&
       !match.extras.preview_story_cutscene() && !match.extras.preview_period_banner() &&
       !match.extras.preview_set_piece() && !match.extras.preview_xp_card() && !match.extras.preview_match_stats()) {
        constexpr int tw=256,th=24;
        const int tx=rtl ? (pitch.x+pitch.w-tw-10) : (pitch.x+10);
        const int ty=pitch.y+8;
        const bool is_alert=(etoast.kind==ClassicEventToastKind::keeper_stun);
        const bool is_et=(etoast.kind==ClassicEventToastKind::extra_time);
        const SDL_Color bg=is_alert ? SDL_Color{92,26,30,255}
            : (is_et ? SDL_Color{42,46,20,255} : SDL_Color{18,58,48,255});
        const SDL_Color bd=is_alert ? SDL_Color{242,102,102,255}
            : (is_et ? gold : SDL_Color{96,214,152,255});
        const SDL_Color fg=is_alert ? SDL_Color{255,216,216,255}
            : (is_et ? gold : SDL_Color{204,255,220,255});
        fill(renderer,tx,ty,tw,th,bg);
        outline(renderer,{tx,ty,tw,th},bd);
        cache.draw_label(renderer,etoast.label,
                         tx+6,ty+4,tw-12,16,11,fg,true,rtl,true,false);
    }
    if(match.extras.is_rewinding()) {
        const auto rbadge=classic_ct2_pick(match.language,L"INSTANT REPLAY",L"\u0625\u0639\u0627\u062F\u0629 \u0641\u0648\u0631\u064A\u0629",L"\u30EA\u30D7\u30EC\u30A4");
        const int rbx=rtl ? (pitch.x+8) : (pitch.x+pitch.w-162);
        fill(renderer,rbx,pitch.y+8,154,24,ink);
        outline(renderer,{rbx,pitch.y+8,154,24},gold);
        cache.draw_label(renderer,rbadge,"REPLAY",rtl ? (pitch.x+14) : (pitch.x+pitch.w-156),pitch.y+11,142,18,13,gold,true,rtl,true,false);
    }
    bool kickoff_decor_active=false;
    {
        const bool modal_blocks_kickoff=
            ct2_viewport_active ||
            match.story.active() || match.extras.frontend_active() || tactics_active(match) ||
            match.duel_cutin.active() || match.extras.preview_period_banner() ||
            match.extras.preview_pk_shootout() || match.extras.campaign_loop().intro_active() ||
            match.extras.save_browser().active() || match.extras.replay_theater().active() ||
            match.extras.keybind_help().active() || match.extras.stats_drawer().active() ||
            match.extras.settings_card().active() || match.extras.mod_browser().active() ||
            (match.flow.stage==ClassicMatchFlowStage::finished || session.phase==FieldSessionPhase::match_result_pending);
        const bool pre_kickoff_auto=
            (session.phase==FieldSessionPhase::kickoff_control_pending ||
             session.phase==FieldSessionPhase::goal_kickoff_pending) &&
            !match.extras.render_check_active() && rebirth_fx;
        ClassicKickoffDecorInput kin{};
        kin.active=match.preview_kickoff || pre_kickoff_auto;
        kin.suppressed_by_modal=modal_blocks_kickoff;
        kin.suppress_on_original_render_check=
            match.extras.render_check_active() &&
            match.extras.difficulty().id==agy::DifficultyProfileId::original &&
            !match.preview_kickoff;
        kin.stage0=match.flow.original.stage<34u ? match.flow.original.stage : std::uint8_t{0};
        kin.home_formation=field.teams[0].formation;
        kin.away_formation=field.teams[1].formation;
        kin.difficulty_id=match.extras.difficulty().id;
        kin.difficulty_label=match.extras.difficulty_badge(match.language);
        kin.shader_label=match.extras.shader_label(match.language);
        kin.weather_kind=match.foundation.is_initialized()
            ? match.foundation.ecs().weather_state().kind
            : StadiumWeatherKind::clear;
        kin.weather_preset_id=match.preview_weather_id;
        kin.sprite_pack=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
        kin.language=match.language;
        const auto kview=build_classic_kickoff_decor_view(kin);
        kickoff_decor_active=kview.active;
        if(kview.active) {
            const int kx=pitch.x+14,kw=pitch.w-28;
            const int top_y=pitch.y+8,top_h=54;
            const SDL_Color wacc{kview.weather_accent_color.r,kview.weather_accent_color.g,kview.weather_accent_color.b,255};
            fill(renderer,kx,top_y,kw,top_h,ink);
            outline(renderer,{kx,top_y,kw,top_h},gold);
            fill(renderer,kview.active_edge_on_right ? (kx+kw-4) : (kx+1),top_y+3,3,top_h-6,gold);

            constexpr int sc_w=134,wp_w=146;
            const int sc_x=rtl ? (kx+kw-8-sc_w) : (kx+8);
            const int wp_x=rtl ? (kx+8) : (kx+kw-8-wp_w);
            const int kt_x=rtl ? (wp_x+wp_w+6) : (sc_x+sc_w+6);
            const int kt_w=std::max(100,kw-16-sc_w-wp_w-12);
            fill(renderer,sc_x,top_y+5,sc_w,19,SDL_Color{20,52,72,255});
            outline(renderer,{sc_x,top_y+5,sc_w,19},SDL_Color{96,178,214,255});
            cache.draw_label(renderer,kview.stage_cup_badge,
                             sc_x+3,top_y+6,sc_w-6,17,9,SDL_Color{188,236,252,255},true,rtl,true,false);
            cache.draw_label(renderer,kview.kickoff_title,
                             kt_x,top_y+4,kt_w,20,13,gold,true,rtl,true,false);
            fill(renderer,wp_x,top_y+5,wp_w,19,SDL_Color{18,46,62,255});
            outline(renderer,{wp_x,top_y+5,wp_w,19},wacc);
            cache.draw_label(renderer,kview.weather_pill,
                             wp_x+3,top_y+6,wp_w-6,17,9,wacc,true,rtl,true,false);

            draw_sdl_kit_chip(renderer,kx+12,top_y+31,10,6,13,kview.display_left_kit,paper);
            draw_sdl_kit_chip(renderer,kx+kw-28,top_y+31,10,6,13,kview.display_right_kit,paper);
            constexpr int gk_w=96;
            const int gk_x=rtl ? (kx+36) : (kx+kw-36-gk_w);
            const int fm_x=rtl ? (gk_x+gk_w+8) : (kx+36);
            const int fm_w=std::max(100,kw-72-gk_w-8);
            cache.draw_label(renderer,kview.formation_line,
                             fm_x,top_y+29,fm_w,18,12,paper,true,rtl,true,false);
            fill(renderer,gk_x,top_y+29,gk_w,18,SDL_Color{20,68,54,255});
            outline(renderer,{gk_x,top_y+29,gk_w,18},SDL_Color{96,214,152,255});
            cache.draw_label(renderer,kview.gk_badge,
                             gk_x+3,top_y+30,gk_w-6,16,9,SDL_Color{192,250,214,255},true,rtl,true,false);

            const int bot_y=pitch.y+pitch.h-48,bot_h=40;
            fill(renderer,kx,bot_y,kw,bot_h,ink);
            outline(renderer,{kx,bot_y,kw,bot_h},gold);
            fill(renderer,kview.active_edge_on_right ? (kx+kw-4) : (kx+1),bot_y+3,3,bot_h-6,gold);
            constexpr int sh_w=146,pr_w=146;
            const int sh_x=rtl ? (kx+kw-10-sh_w) : (kx+10);
            const int pr_x=rtl ? (kx+10) : (kx+kw-10-pr_w);
            const int bh_x=rtl ? (pr_x+pr_w+8) : (sh_x+sh_w+8);
            const int bh_w=std::max(90,kw-20-sh_w-pr_w-16);
            fill(renderer,sh_x,bot_y+9,sh_w,22,SDL_Color{20,46,66,255});
            outline(renderer,{sh_x,bot_y+9,sh_w,22},SDL_Color{96,178,214,255});
            cache.draw_label(renderer,kview.shader_chip,
                             sh_x+4,bot_y+11,sh_w-8,18,9,SDL_Color{188,236,252,255},true,rtl,true,false);
            cache.draw_label(renderer,kview.bottom_controls_hint,
                             bh_x,bot_y+11,bh_w,18,10,paper,false,rtl,true,false);
            fill(renderer,pr_x,bot_y+8,pr_w,24,SDL_Color{24,78,62,255});
            outline(renderer,{pr_x,bot_y+8,pr_w,24},gold);
            fill(renderer,kview.active_edge_on_right ? (pr_x+pr_w-3) : pr_x,bot_y+8,3,24,gold);
            cache.draw_label(renderer,kview.prompt_pill,
                             pr_x+4,bot_y+11,pr_w-8,18,10,gold,true,rtl,true,false);
            if(!match.extras.render_check_active() || match.preview_weather_report) {
                const auto wr=match.sp_runtime.build_weather_report_view(match.language);
                if(wr.visible) {
                    const int wy=top_y+top_h+6,wh=38;
                    fill(renderer,kx,wy,kw,wh,SDL_Color{14,34,48,255});
                    outline(renderer,{kx,wy,kw,wh},SDL_Color{96,178,214,255});
                    cache.draw_label(renderer,wr.header_line,
                                     kx+8,wy+3,kw-16,16,9,SDL_Color{188,236,252,255},true,rtl,true,false);
                    cache.draw_label(renderer,wr.weather_pitch_line,
                                     kx+8,wy+19,kw-16,16,9,paper,false,rtl,true,false);
                }
            }
        }
    }
    if((paused && !match.story.active() && !match.extras.frontend_active() &&
        !match.extras.save_browser().active() && !match.extras.replay_theater().active() &&
        !match.extras.keybind_help().active() && !match.extras.stats_drawer().active() &&
        !match.extras.settings_card().active() &&
        !match.extras.mod_browser().active() &&
        !match.preview_kickoff &&
        !match.extras.campaign_loop().intro_active()) || !message.empty()) {
        const auto pause_sb=match.extras.build_campaign_stage_badge(state,match.flow,match.language);
        const bool legacy_pause_render_check=
            match.extras.render_check_active() &&
            match.extras.difficulty().id==agy::DifficultyProfileId::original &&
            !match.perf_hud_visible &&
            !match.mod_manager.has_mod() &&
            !match.preview_pause_menu;
        const bool show_pause_modal=paused &&
            ((message.empty() &&
              (match.extras.focus_loss_paused() || match.preview_pause_menu || !match.extras.render_check_active())) ||
             (!message.empty() && !match.extras.render_check_active()));
        if(show_pause_modal) {
            const auto pcfg=match.extras.build_pause_config_strip(state,match.flow,match.audio_mixer,match.language);
            const auto [ftitle,fhelp]=ClassicHostOfflineExtras::focus_loss_pause_texts(match.language);
            ClassicPauseMenuBuildInput pbi{};
            pbi.flow_stage=match.flow.stage;
            pbi.flow_period=match.flow.period;
            pbi.stage_badge=pause_sb.badge_text;
            pbi.difficulty_label=pcfg.difficulty_label;
            pbi.shader_label=pcfg.shader_label;
            pbi.sound_label=pcfg.sound_label;
            pbi.focus_loss_title=std::wstring(ftitle);
            pbi.focus_loss_help=std::wstring(fhelp);
            pbi.custom_message=std::wstring(message.begin(),message.end());
            pbi.audio_muted=pcfg.audio_muted;
            pbi.focus_loss=match.extras.focus_loss_paused();
            pbi.play_stopped=!message.empty();
            pbi.selected_index=match.pause_menu_cursor;
            pbi.active=true;
            const auto pmv=build_classic_pause_menu_overlay_view(state,pbi,match.language);

            const int bw=std::min(516,pitch.w-24),bh=236;
            const int bx=pitch.x+(pitch.w-bw)/2;
            const int by=std::max(pitch.y+8,pitch.y+(pitch.h-bh)/2-28);
            fill(renderer,bx,by,bw,bh,ink);
            outline(renderer,{bx,by,bw,bh},gold);
            outline(renderer,{bx+3,by+3,bw-6,bh-6},paper);

            constexpr int sb_w=156;
            const int sb_x=rtl ? (bx+14) : (bx+bw-14-sb_w);
            fill(renderer,sb_x,by+12,sb_w,20,SDL_Color{22,74,56,255});
            outline(renderer,{sb_x,by+12,sb_w,20},gold);
            cache.draw_label(renderer,pmv.stage_badge,
                             sb_x+4,by+13,sb_w-8,18,10,SDL_Color{196,255,214,255},true,rtl,true,false);
            const int ftx=rtl ? (bx+14+sb_w+10) : (bx+16);
            const int ftw=bw-30-sb_w-10;
            cache.draw_label(renderer,pmv.title,
                             ftx,by+10,ftw,24,18,pmv.focus_loss ? gold : paper,true,rtl,false,false);
            cache.draw_label(renderer,pmv.subtitle,
                             bx+16,by+34,bw-32,18,11,SDL_Color{214,228,220,255},false,rtl,false,true);

            constexpr int top_gap=6;
            const int top_w=(bw-28-top_gap*2)/3;
            const int top_y=by+55;
            for(std::size_t col=0u;col<3u;++col) {
                const int tx_p=bx+14+static_cast<int>(col)*(top_w+top_gap);
                const std::size_t logical_top=rtl ? (2u-col) : col;
                const bool is_score_pill=(logical_top==0u);
                const SDL_Color tbg=is_score_pill ? SDL_Color{26,64,54,255} : SDL_Color{20,44,60,255};
                const SDL_Color tbd=is_score_pill ? gold : SDL_Color{90,136,154,255};
                const SDL_Color tfg=is_score_pill ? SDL_Color{255,244,196,255} : SDL_Color{214,238,242,255};
                fill(renderer,tx_p,top_y,top_w,21,tbg);
                outline(renderer,{tx_p,top_y,top_w,21},tbd);
                cache.draw_label(renderer,pmv.top_summary_display_pills[col],
                                 tx_p+4,top_y+2,top_w-8,17,10,tfg,true,rtl,true,false);
            }

            constexpr int col_gap=8,row_gap=5,row_h=26;
            const int col_w=(bw-28-col_gap)/2;
            const int grid_y=by+82;
            for(std::size_t r=0u;r<3u;++r) {
                const int ay=grid_y+static_cast<int>(r)*(row_h+row_gap);
                for(std::size_t c=0u;c<2u;++c) {
                    const std::size_t logical_c=rtl ? (1u-c) : c;
                    const std::size_t idx=r*2u+logical_c;
                    const auto& act=pmv.actions[idx];
                    const int ax=bx+14+static_cast<int>(c)*(col_w+col_gap);
                    const SDL_Color abg=act.selected ? SDL_Color{28,86,66,255} : SDL_Color{20,40,54,255};
                    const SDL_Color abd=act.selected ? gold : SDL_Color{72,106,124,255};
                    const SDL_Color afg=act.selected ? SDL_Color{255,246,204,255} : SDL_Color{226,238,232,255};
                    fill(renderer,ax,ay,col_w,row_h,abg);
                    outline(renderer,{ax,ay,col_w,row_h},abd);
                    if(act.selected) {
                        const int strip_x=rtl ? (ax+col_w-4) : (ax+1);
                        fill(renderer,strip_x,ay+2,3,row_h-4,SDL_Color{255,208,84,255});
                    }
                    constexpr int tag_w=54;
                    const int tag_x=rtl ? (ax+6) : (ax+col_w-6-tag_w);
                    const SDL_Color tag_bg=act.selected ? SDL_Color{18,54,42,255} : SDL_Color{16,32,44,255};
                    const SDL_Color tag_bd=act.selected ? SDL_Color{214,180,82,255} : SDL_Color{78,108,124,255};
                    const SDL_Color tag_fg=act.selected ? gold : SDL_Color{174,208,200,255};
                    fill(renderer,tag_x,ay+4,tag_w,row_h-8,tag_bg);
                    outline(renderer,{tag_x,ay+4,tag_w,row_h-8},tag_bd);
                    cache.draw_label(renderer,act.shortcut_tag,
                                     tag_x+2,ay+5,tag_w-4,row_h-10,10,tag_fg,true,rtl,true,false);
                    const int lbl_x=rtl ? (tag_x+tag_w+6) : (ax+10);
                    const int lbl_w=col_w-tag_w-22;
                    cache.draw_label(renderer,act.label,
                                     lbl_x,ay+3,lbl_w,row_h-6,13,afg,act.selected,rtl,false,false);
                }
            }

            constexpr int cfg_gap=5;
            const int cfg_w=(bw-28-cfg_gap*3)/4;
            const int cfg_y=by+176;
            for(std::size_t col=0u;col<4u;++col) {
                const int cx_p=bx+14+static_cast<int>(col)*(cfg_w+cfg_gap);
                const std::size_t logical_idx=rtl ? (3u-col) : col;
                const bool is_muted_pill=(logical_idx==3u && pmv.audio_muted);
                const SDL_Color cbg=is_muted_pill ? SDL_Color{118,32,36,255} : SDL_Color{22,48,64,255};
                const SDL_Color cbd=is_muted_pill ? SDL_Color{255,196,86,255} : SDL_Color{86,120,136,255};
                const SDL_Color cfg=is_muted_pill ? SDL_Color{255,228,162,255} : SDL_Color{204,236,222,255};
                fill(renderer,cx_p,cfg_y,cfg_w,22,cbg);
                outline(renderer,{cx_p,cfg_y,cfg_w,22},cbd);
                cache.draw_label(renderer,pmv.config_display_pills[col],
                                 cx_p+3,cfg_y+2,cfg_w-6,18,10,cfg,true,rtl,true,false);
            }
            cache.draw_label(renderer,pmv.footer_hint,
                             bx+14,by+206,bw-28,20,11,SDL_Color{188,216,204,255},false,rtl,true,false);
            if(!legacy_pause_render_check) {
                const std::uint8_t p_stage=session.experience ? session.experience->opponent_stage : std::uint8_t{0};
                const std::uint8_t p_away=static_cast<std::uint8_t>((static_cast<unsigned>(p_stage)+3u)%classic_team_kit_count);
                const auto p_swatch=build_classic_kit_shader_swatch_view(
                    match.foundation,match.sprite_renderer ? &*match.sprite_renderer : nullptr,
                    p_away,match.extras.shader_label(match.language),match.language);
                {
                    const ClassicKitShaderSwatchView& ksv=p_swatch;
                    const int sx=bx,sy=by+bh+4,sw=bw,sh=22;
                    const SDL_Color sbg=ksv.custom_glsl_active ? SDL_Color{18,52,66,255} : SDL_Color{20,40,54,255};
                    const SDL_Color sbd=ksv.custom_glsl_active ? SDL_Color{110,235,168,255} : SDL_Color{82,120,140,255};
                    fill(renderer,sx,sy,sw,sh,sbg);
                    outline(renderer,{sx,sy,sw,sh},sbd);
                    constexpr int box_s=12,gap_s=4;
                    const int sq_y=sy+std::max(1,(sh-box_s)/2);
                    const int h_x=ksv.right_to_left ? (sx+sw-6-box_s) : (sx+6);
                    const int a_x=ksv.right_to_left ? (h_x-gap_s-box_s) : (h_x+box_s+gap_s);
                    fill(renderer,h_x,sq_y,box_s,box_s,sdl_rgb(ksv.home_primary));
                    fill(renderer,h_x+box_s/3,sq_y+1,std::max(2,box_s/3),box_s-2,sdl_rgb(ksv.home_secondary));
                    outline(renderer,{h_x,sq_y,box_s,box_s},paper);
                    fill(renderer,a_x,sq_y,box_s,box_s,sdl_rgb(ksv.away_primary));
                    fill(renderer,a_x+box_s/3,sq_y+1,std::max(2,box_s/3),box_s-2,sdl_rgb(ksv.away_secondary));
                    outline(renderer,{a_x,sq_y,box_s,box_s},paper);
                    const int tx_s=ksv.right_to_left ? (sx+6) : (a_x+box_s+6);
                    const int tw_s=std::max(40,sw-(box_s*2+gap_s+18));
                    const std::wstring combined=ksv.kit_label+L" \u00B7 "+ksv.shader_badge;
                    cache.draw_label(renderer,combined,
                                     tx_s,sy+2,tw_s,sh-4,10,
                                     ksv.custom_glsl_active ? SDL_Color{188,255,220,255} : gold,
                                     true,ksv.right_to_left,true,false);
                }
            }
        }
        fill(renderer,0,664,width,56,ink);
        const std::wstring wmsg=!message.empty()
            ? std::wstring(message.begin(),message.end())
            : (match.extras.focus_loss_paused()
                ? (std::wstring(ClassicHostOfflineExtras::focus_loss_pause_texts(match.language).first)+L" - "+
                   std::wstring(ClassicHostOfflineExtras::focus_loss_pause_texts(match.language).second))
                : (std::wstring(classic_banner_text(ClassicBannerKind::paused,match.language))+L" - "+
                   std::wstring(classic_ct2_pick(match.language,L"Press Space to continue.",L"\u0627\u0636\u063a\u0637 Space \u0644\u0644\u0645\u062a\u0627\u0628\u0639\u0629.",L"Space \u3067\u518d\u958b"))));
        const std::string amsg=!message.empty() ? message
            : (match.extras.focus_loss_paused() ? "Paused (window unfocused). Space/Click to resume." : "Paused. Press Space to continue.");
        if(paused && message.empty()) {
            constexpr int sb_w=154;
            const int sb_x=rtl ? 26 : (width-26-sb_w);
            const int msg_x=rtl ? (26+sb_w+12) : 26;
            fill(renderer,sb_x,680,sb_w,24,SDL_Color{22,74,56,255});
            outline(renderer,{sb_x,680,sb_w,24},gold);
            cache.draw_label(renderer,pause_sb.badge_text,
                             sb_x+4,682,sb_w-8,20,11,SDL_Color{196,255,214,255},true,rtl,true,false);
            cache.draw_label(renderer,wmsg,amsg,msg_x,678,width-52-sb_w-12,32,18,paper,false,rtl,false,true);
        } else {
            cache.draw_label(renderer,wmsg,amsg,26,678,width-52,32,18,paper,false,rtl,false,true);
        }
    } else {
        const bool legacy_render_check=
            match.extras.render_check_active() &&
            match.extras.difficulty().id==agy::DifficultyProfileId::original &&
            !match.perf_hud_visible &&
            !match.extras.goal_fx().preview_enabled() &&
            !match.extras.preview_period_banner() &&
            !match.extras.preview_pk_shootout() &&
            !match.duel_cutin.active();
        if(legacy_render_check) {
            const auto hk=match.extras.build_hotkey_footer_bar(match.language,match.audio_mixer.is_muted());
            const int f_x=26,f_y=682,f_w=width-52,f_h=26;
            fill(renderer,f_x,f_y,f_w,f_h,ink);
            outline(renderer,{f_x,f_y,f_w,f_h},SDL_Color{72,96,112,255});
            constexpr int gap=5;
            const int pill_w=(f_w-14-gap*5)/6;
            for(std::size_t col=0;col<6u;++col) {
                const int px_box=f_x+7+static_cast<int>(col)*(pill_w+gap);
                const bool hm=hk.pills[col].highlight_muted;
                fill(renderer,px_box,f_y+3,pill_w,f_h-6,hm ? SDL_Color{122,34,38,255} : SDL_Color{22,48,64,255});
                outline(renderer,{px_box,f_y+3,pill_w,f_h-6},hm ? SDL_Color{255,196,86,255} : SDL_Color{86,120,136,255});
                cache.draw_label(renderer,hk.pills[col].full_text,
                                 px_box+4,f_y+4,pill_w-8,f_h-8,11,
                                 hm ? SDL_Color{255,228,162,255} : SDL_Color{218,236,226,255},true,rtl,true,false);
            }
        } else {
            const auto footer_sb=match.extras.build_campaign_stage_badge(state,match.flow,match.language);
            const auto tactics_k=ClassicKeybindHelpOverlay::format_physical_key_name(
                match.extras.custom_keybinds().tactics_vk,match.language);
            const auto tb=build_classic_footer_toolbar(
                match.language,footer_sb.badge_text,tactics_k,
                match.audio_mixer.is_muted(),match.perf_hud_visible);
            const auto tlay=compute_classic_footer_toolbar_layout(26,682,width-52,26,rtl);
            fill(renderer,tlay.bar_rect.x,tlay.bar_rect.y,tlay.bar_rect.w,tlay.bar_rect.h,ink);
            outline(renderer,{tlay.bar_rect.x,tlay.bar_rect.y,tlay.bar_rect.w,tlay.bar_rect.h},SDL_Color{72,96,112,255});
            if(rebirth_fx) {
                fill(renderer,rtl ? (tlay.bar_rect.right()-4) : (tlay.bar_rect.x+1),tlay.bar_rect.y+2,3,tlay.bar_rect.h-4,gold);
            }
            fill(renderer,tlay.stage_rect.x,tlay.stage_rect.y,tlay.stage_rect.w,tlay.stage_rect.h,SDL_Color{22,74,56,255});
            outline(renderer,{tlay.stage_rect.x,tlay.stage_rect.y,tlay.stage_rect.w,tlay.stage_rect.h},gold);
            cache.draw_label(renderer,tb.stage_badge,
                             tlay.stage_rect.x+3,tlay.stage_rect.y+1,tlay.stage_rect.w-6,tlay.stage_rect.h-2,10,
                             SDL_Color{196,255,214,255},true,rtl,true,false);
            for(std::size_t col=0u;col<7u;++col) {
                const auto& pr=tlay.pill_rects[col];
                const auto& pill=tb.pills[col];
                const SDL_Color pbg=pill.highlight_muted ? SDL_Color{122,34,38,255}
                    : (pill.highlight_hud ? SDL_Color{20,76,66,255} : SDL_Color{22,48,64,255});
                const SDL_Color pbd=pill.highlight_muted ? SDL_Color{255,196,86,255}
                    : (pill.highlight_hud ? SDL_Color{110,235,168,255} : SDL_Color{86,120,136,255});
                const SDL_Color pfg=pill.highlight_muted ? SDL_Color{255,228,162,255}
                    : (pill.highlight_hud ? SDL_Color{190,255,212,255} : SDL_Color{218,236,226,255});
                fill(renderer,pr.x,pr.y,pr.w,pr.h,pbg);
                outline(renderer,{pr.x,pr.y,pr.w,pr.h},pbd);
                cache.draw_label(renderer,pill.full_text,
                                 pr.x+3,pr.y+1,pr.w-6,pr.h-2,10,pfg,true,rtl,true,false);
            }
        }
    }
    if(match.mod_hook_banner && match.mod_hook_banner->has_notification && match.mod_banner_ticks>0u &&
       !match.extras.frontend_active() && !match.extras.mod_browser().active() &&
       !match.extras.save_browser().active() && !match.extras.keybind_help().active() &&
       !match.extras.stats_drawer().active() && !match.extras.settings_card().active() &&
       !match.extras.campaign_loop().intro_active() &&
       !match.extras.build_period_banner(match.state,match.flow,match.language).active &&
       !match.duel_cutin.active() &&
       !build_classic_boss_moment_banner_view(
           match.foundation,state,match.language,rebirth_fx,match.mod_manager.name_overrides(match.language)).active &&
       !match.extras.duel_overlay().build_snapshot(match.state,match.language).active) {
        const auto banner_msg=match.mod_manager.format_hook_banner(*match.mod_hook_banner,match.language);
        if(!banner_msg.empty()) {
            const int toast_w=std::min(500,pitch.w-24),toast_h=28;
            const int toast_x=pitch.x+(pitch.w-toast_w)/2,toast_y=pitch.y+8;
            fill(renderer,toast_x,toast_y,toast_w,toast_h,ink);
            outline(renderer,{toast_x,toast_y,toast_w,toast_h},gold);
            cache.draw_label(renderer,banner_msg,match.mod_hook_banner->banner_message,
                             toast_x+10,toast_y+4,toast_w-20,20,14,gold,true,rtl,true,false);
        }
    }
    if(const auto bm=build_classic_boss_moment_banner_view(
           match.foundation,state,match.language,rebirth_fx,match.mod_manager.name_overrides(match.language));
       bm.active && !match.extras.frontend_active() && !match.extras.mod_browser().active() &&
       !match.extras.save_browser().active() && !match.extras.keybind_help().active() &&
       !match.extras.stats_drawer().active() && !match.extras.settings_card().active() &&
       !match.extras.campaign_loop().intro_active()) {
        const bool top_busy=match.duel_cutin.active() ||
                            match.extras.duel_overlay().build_snapshot(state,match.language).active ||
                            match.extras.build_period_banner(state,match.flow,match.language).active;
        const int bw=top_busy ? std::min(380,pitch.w-40) : std::min(392,pitch.w-164);
        const int bh=52;
        const int bx=pitch.x+(pitch.w-bw)/2;
        const int by=top_busy ? (pitch.y+pitch.h-bh-74) : (pitch.y+10);
        const SDL_Color bm_bg{22,18,46,255};
        const SDL_Color bm_bd=bm.tier>=2u ? gold : SDL_Color{96,214,255,255};
        fill(renderer,bx,by,bw,bh,bm_bg);
        outline(renderer,{bx,by,bw,bh},bm_bd);
        outline(renderer,{bx+3,by+3,bw-6,bh-6},SDL_Color{96,196,255,255});
        constexpr int badge_w=148;
        const int badge_x=rtl ? (bx+bw-12-badge_w) : (bx+12);
        const int title_x=rtl ? (bx+12) : (badge_x+badge_w+10);
        const int title_w=std::max(120,bw-24-badge_w-10);
        fill(renderer,badge_x,by+7,badge_w,20,SDL_Color{88,36,96,255});
        outline(renderer,{badge_x,by+7,badge_w,20},bm_bd);
        cache.draw_label(renderer,bm.badge_label,
                         badge_x+4,by+9,badge_w-8,16,11,gold,true,rtl,true,false);
        cache.draw_label(renderer,bm.title_line,
                         title_x,by+7,title_w,20,14,SDL_Color{255,244,196,255},true,rtl,false,false);
        cache.draw_label(renderer,bm.detail_line,
                         bx+12,by+30,bw-24,16,12,SDL_Color{178,232,255,255},false,rtl,false,false);
    }
    return kickoff_decor_active;
}

SDL_Rect classic_sdl_pitch_rect(int width,const Match& match) noexcept {
    const auto panel=panel_for(match);
    const bool rtl=panel.right_to_left;
    const bool rebirth_fx=match.extras.difficulty().id!=agy::DifficultyProfileId::original;
    const auto sgeo=compute_classic_widescreen_stage_geometry(width,rtl,rebirth_fx);
    return SDL_Rect{sgeo.pitch_x,sgeo.pitch_y,sgeo.pitch_w,sgeo.pitch_h};
}

ClassicPresentViewport classic_sdl_foundation_viewport(int width,const Match& match) noexcept {
    const SDL_Rect base_pitch=classic_sdl_pitch_rect(width,match);
    const auto story_fx=match.story.current_screen_fx();
    const auto cutin_fx=match.duel_cutin.current_screen_fx();
    const auto fframe=compute_classic_foundation_camera_framing(
        match.foundation,match.extras.render_check_active());
    const int shake_x=story_fx.shake_active() ? story_fx.shake_offset_x
        : (cutin_fx.shake_active() ? cutin_fx.shake_offset_x : fframe.offset_x);
    const int shake_y=story_fx.shake_active() ? story_fx.shake_offset_y
        : (cutin_fx.shake_active() ? cutin_fx.shake_offset_y : fframe.offset_y);
    const auto zrect=compute_classic_zoomed_pitch_rect(
        ClassicCutInRect{base_pitch.x+shake_x,base_pitch.y+shake_y,base_pitch.w,base_pitch.h},
        fframe);
    ClassicPresentViewport vp{};
    vp.content_x=zrect.x;
    vp.content_y=zrect.y;
    vp.content_width=zrect.w;
    vp.content_height=zrect.h;
    vp.logical_width=256;
    vp.logical_height=240;
    return vp;
}

void apply_sdl_shader_overlay(SDL_Renderer* renderer,int width,int height,const ClassicHostOfflineExtras& extras) {
    if(extras.is_shader_passthrough())return;
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    const auto& sp=extras.shader();
    if(sp.warmth>0.0f) {
        SDL_SetRenderDrawColor(renderer,255,210,140,static_cast<Uint8>(std::min(255,static_cast<int>(sp.warmth*45.0f))));
        const SDL_Rect full{0,0,width,height};
        SDL_RenderFillRect(renderer,&full);
    } else if(sp.id==ClassicShaderPresetId::lcd_handheld) {
        SDL_SetRenderDrawColor(renderer,180,210,145,22);
        const SDL_Rect full{0,0,width,height};
        SDL_RenderFillRect(renderer,&full);
    }
    if(sp.scanline_strength>0.0f) {
        SDL_SetRenderDrawColor(renderer,0,0,0,static_cast<Uint8>(std::min(255,static_cast<int>(sp.scanline_strength*96.0f))));
        for(int y=1;y<height;y+=2)SDL_RenderDrawLine(renderer,0,y,width,y);
    }
    if(sp.mask_strength>0.0f) {
        SDL_SetRenderDrawColor(renderer,0,0,0,static_cast<Uint8>(std::min(255,static_cast<int>(sp.mask_strength*36.0f))));
        for(int x=2;x<width;x+=3)SDL_RenderDrawLine(renderer,x,0,x,height);
    }
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_NONE);
}

template<class T,void(*Destroy)(T*)>
using SdlPtr=std::unique_ptr<T,decltype(Destroy)>;

struct ClassicSdlGlContext {
    SdlPtr<SDL_Window,SDL_DestroyWindow> gl_window{nullptr,SDL_DestroyWindow};
    SDL_GLContext gl_ctx=nullptr;

    ClassicSdlGlContext()=default;
    ~ClassicSdlGlContext() { reset(); }
    ClassicSdlGlContext(const ClassicSdlGlContext&)=delete;
    ClassicSdlGlContext& operator=(const ClassicSdlGlContext&)=delete;

    bool active() const noexcept { return gl_window!=nullptr && gl_ctx!=nullptr; }

    bool make_current() const noexcept {
        return active() && SDL_GL_MakeCurrent(gl_window.get(),gl_ctx)==0;
    }

    void reset() noexcept {
        if(gl_ctx!=nullptr) {
            SDL_GL_MakeCurrent(nullptr,nullptr);
            SDL_GL_DeleteContext(gl_ctx);
            gl_ctx=nullptr;
        }
        gl_window.reset();
    }

    bool try_create(bool hidden=true) noexcept {
        reset();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE,8);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE,8);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,8);
        SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE,8);
        const Uint32 flags=SDL_WINDOW_OPENGL | (hidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
        gl_window.reset(SDL_CreateWindow("Captain GL 3.3 Core Context",
                                         SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,
                                         64,64,flags));
        if(!gl_window)return false;
        gl_ctx=SDL_GL_CreateContext(gl_window.get());
        if(!gl_ctx) {
            gl_window.reset();
            return false;
        }
        if(SDL_GL_MakeCurrent(gl_window.get(),gl_ctx)!=0) {
            reset();
            return false;
        }
        return true;
    }
};

void present(SDL_Renderer* renderer,int width,Match& match,bool paused,const std::string& message,bool recording,
             ClassicSdlRenderCache& cache,const ClassicSdlGlContext* gl_ctx=nullptr) {
    match.presented_placeholder.reset();
    const bool ct2_fx_suppress=match.ct2_cinematic_enabled || match.ct2_preview_scene!=ClassicCt2SceneKind::none;
    const bool apply_fx=!ct2_fx_suppress && match.foundation.is_initialized() &&
        (classic_foundation_has_active_fx(match.foundation) ||
         match.foundation.active_backend_kind()!=RenderBackendKind::software_reference);
    if(apply_fx) {
        draw(renderer,width,match,paused,message,recording,cache,ClassicSdlDrawLayer::world_only);
        if(gl_ctx && gl_ctx->active()) {
            (void)gl_ctx->make_current();
        }
        auto fx_surface=ClassicRgbaSurface::create(width,height,ClassicPixelFormat::bgra8888);
        if(SDL_RenderReadPixels(renderer,nullptr,SDL_PIXELFORMAT_ARGB8888,fx_surface.data(),fx_surface.stride)==0) {
            const auto vp=classic_sdl_foundation_viewport(width,match);
            const SDL_Rect base_pitch=classic_sdl_pitch_rect(width,match);
            const ClassicCutInRect pitch_clip{base_pitch.x,base_pitch.y,base_pitch.w,base_pitch.h};
            if(render_classic_fx_clipped_to_pitch(
                   match.foundation,fx_surface,vp,builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel),pitch_clip)) {
                if(auto* tex=cache.ensure_fx_texture(renderer,width,height)) {
                    SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_NONE);
                    SDL_UpdateTexture(tex,nullptr,fx_surface.data(),fx_surface.stride);
                    const SDL_Rect dst{0,0,width,height};
                    SDL_RenderSetClipRect(renderer,&base_pitch);
                    SDL_RenderCopy(renderer,tex,nullptr,&dst);
                    SDL_RenderSetClipRect(renderer,nullptr);
                }
            }
        }
        draw(renderer,width,match,paused,message,recording,cache,ClassicSdlDrawLayer::ui_and_modals_only);
    } else {
        draw(renderer,width,match,paused,message,recording,cache,ClassicSdlDrawLayer::all);
    }
    apply_sdl_shader_overlay(renderer,width,height,match.extras);
    SDL_RenderPresent(renderer);
    if(!match.playback && is_placeholder_presentation_pending(match.state.session))
        match.presented_placeholder=Match::PresentedPlaceholder{match.state.session.phase,match.state.last_sequence};
}

void draw(SDL_Renderer* renderer,int width,const Match& match,bool paused,const std::string& message,bool recording) {
    ClassicSdlRenderCache cache{};
    draw(renderer,width,match,paused,message,recording,cache);
    cache.reset();
}

void present(SDL_Renderer* renderer,int width,Match& match,bool paused,const std::string& message,bool recording) {
    ClassicSdlRenderCache cache{};
    present(renderer,width,match,paused,message,recording,cache);
    cache.reset();
}

void render_check(const Options& options,Match& match) {
    ClassicSdlGlContext gl_ctx{};
    if(options.foundation.renderer_mode==ClassicFoundationRendererMode::gl &&
       match.foundation.active_backend_kind()!=RenderBackendKind::opengl_33_core) {
        if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
            match.foundation.shutdown();
            init_classic_sdl_foundation(match,options);
        }
    }
    SdlPtr<SDL_Surface,SDL_FreeSurface> surface(SDL_CreateRGBSurfaceWithFormat(0,match.display_width,height,32,SDL_PIXELFORMAT_ARGB8888),SDL_FreeSurface);
    if(!surface)throw std::runtime_error(SDL_GetError());
    SdlPtr<SDL_Renderer,SDL_DestroyRenderer> renderer(SDL_CreateSoftwareRenderer(surface.get()),SDL_DestroyRenderer);
    if(!renderer)throw std::runtime_error(SDL_GetError());
    ClassicSdlRenderCache cache{};
    const bool ct2_fx_suppress=match.ct2_cinematic_enabled || match.ct2_preview_scene!=ClassicCt2SceneKind::none;
    const bool apply_fx=!ct2_fx_suppress && match.foundation.is_initialized() &&
        (classic_foundation_has_active_fx(match.foundation) ||
         match.foundation.active_backend_kind()!=RenderBackendKind::software_reference);
    if(apply_fx) {
        draw(renderer.get(),match.display_width,match,true,{},false,cache,ClassicSdlDrawLayer::world_only);
        SDL_RenderPresent(renderer.get());
        if(gl_ctx.active())(void)gl_ctx.make_current();
        if(SDL_MUSTLOCK(surface.get()))SDL_LockSurface(surface.get());
        auto fx_surface=ClassicRgbaSurface::wrap_external(
            surface->pixels,surface->w,surface->h,surface->pitch,ClassicPixelFormat::bgra8888);
        const auto vp=classic_sdl_foundation_viewport(match.display_width,match);
        const SDL_Rect base_pitch=classic_sdl_pitch_rect(match.display_width,match);
        (void)render_classic_fx_clipped_to_pitch(
            match.foundation,fx_surface,vp,builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel),
            ClassicCutInRect{base_pitch.x,base_pitch.y,base_pitch.w,base_pitch.h});
        if(SDL_MUSTLOCK(surface.get()))SDL_UnlockSurface(surface.get());
        draw(renderer.get(),match.display_width,match,true,{},false,cache,ClassicSdlDrawLayer::ui_and_modals_only);
        cache.reset();
        SDL_RenderPresent(renderer.get());
    } else {
        draw(renderer.get(),match.display_width,match,true,{},false,cache,ClassicSdlDrawLayer::all);
        cache.reset();
        SDL_RenderPresent(renderer.get());
    }
    if(gl_ctx.active()) {
        (void)gl_ctx.make_current();
        match.foundation.shutdown();
    }
    gl_ctx.reset();
    if(!match.extras.is_shader_passthrough()) {
        if(SDL_MUSTLOCK(surface.get()))SDL_LockSurface(surface.get());
        match.extras.apply_shader_to_bgra32(
            static_cast<std::uint8_t*>(surface->pixels),surface->w,surface->h,surface->pitch);
        if(SDL_MUSTLOCK(surface.get()))SDL_UnlockSurface(surface.get());
    }
    // Keep CRT FILE handles inside this executable. SDL may use a different CRT.
    std::vector<unsigned char> bytes(static_cast<std::size_t>(match.display_width)*height*4+256);
    SdlPtr<SDL_RWops,SDL_FreeRW> stream(SDL_RWFromMem(bytes.data(),static_cast<int>(bytes.size())),SDL_FreeRW);
    if(!stream || SDL_SaveBMP_RW(surface.get(),stream.get(),0)!=0)
        throw std::runtime_error("Cannot encode render check");
    const auto length=SDL_RWtell(stream.get());
    if(length<=0 || static_cast<std::size_t>(length)>bytes.size())
        throw std::runtime_error("Cannot read render check length");
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4996)
#endif
#ifdef _WIN32
    auto* file=_wfopen(options.render->c_str(),L"wbx");
#else
    auto* file=std::fopen(options.render->c_str(),"wbx");
#endif
#ifdef _MSC_VER
#pragma warning(pop)
#endif
    if(!file)throw std::runtime_error("Cannot create render check. Use a new file path.");
    const auto size=static_cast<std::size_t>(length);
    const auto written=std::fwrite(bytes.data(),1,size,file);
    const auto closed=std::fclose(file);
    if(written!=size || closed!=0) {
        std::error_code ignored;
        fs::remove(*options.render,ignored);
        throw std::runtime_error("Cannot finish writing render check");
    }
}

std::uint8_t sdl_pad_mask_for_event(const SDL_Keysym& key,const ClassicHostCustomKeybinds* kb=nullptr) noexcept {
    const auto vk=sdl_scancode_to_vk(key.scancode);
    if(kb && vk!=0u) {
        if(vk==kb->confirm_vk)return 128u;
        if(vk==kb->cancel_vk)return 64u;
        if(vk==kb->speed_tab_vk)return 32u;
    }
    switch(key.scancode) {
    case SDL_SCANCODE_RIGHT: return 1u;
    case SDL_SCANCODE_LEFT: return 2u;
    case SDL_SCANCODE_DOWN: return 4u;
    case SDL_SCANCODE_UP: return 8u;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return 16u;
    case SDL_SCANCODE_TAB: return 32u;
    case SDL_SCANCODE_X:
    case SDL_SCANCODE_BACKSPACE: return 64u;
    case SDL_SCANCODE_Z: return 128u;
    default: return 0u;
    }
}

bool classic_sdl_overlay_nav_active(const Match& match,const PracticeSdlInput& input) noexcept {
    return match.password_ui.mode!=ClassicPasswordOverlayMode::hidden ||
           match.extras.save_browser().active() || match.extras.stats_drawer().active() ||
           match.extras.keybind_help().active() || match.extras.replay_theater().active() ||
           match.extras.settings_card().active() || match.extras.mod_browser().active() ||
           match.extras.frontend_active() || match.extras.campaign_loop().intro_active() ||
           match.flow.stage==ClassicMatchFlowStage::finished ||
           match.state.session.phase==FieldSessionPhase::match_result_pending ||
           match.story.active() || tactics_active(match) || input.paused;
}

bool handle_classic_sdl_story_action(
    Match& match,
    ClassicStoryActionInput action,
    PracticeSdlInput* input=nullptr,
    bool deterministic_ts=false) {
    const bool handled=dispatch_classic_story_input(
        match.story,match.extras,match.audio_mixer,&match.host_audio,action,match.language);
    if(action!=ClassicStoryActionInput::confirm)return handled;
    const auto choice=match.story.consume_last_dispatched_choice();
    if(choice==CampaignStoryChoiceAction::retry_match) {
        const std::uint8_t cur1=match.story.story_flow().current_stage();
        const std::uint8_t stg0=cur1>=1u && cur1<=34u ? static_cast<std::uint8_t>(cur1-1u) : std::uint8_t{0u};
        if(apply_classic_frontend_stage_selection(stg0,match.content,match.state)) {
            match.stats=ClassicMatchStats{};
            match.seen_story_cutscene=0;
            sync_telemetry_on_load(match);
            match.duel_cutin.sync_choreo_from_state(match.state,match.language);
            match.extras.push_highlight_frame(match.state,deterministic_ts ? 1700000000ULL : 0u);
            if(input)clear_classic_sdl_keys(match,*input);
        }
    } else if(choice==CampaignStoryChoiceAction::view_campaign_password) {
        if(match.password_content && !open_classic_password_display(match,std::array<std::uint8_t,2>{0u,0u})) {
            open_classic_password_entry(match);
        }
    } else if(choice==CampaignStoryChoiceAction::next_stage) {
        const auto ph=match.story.story_flow().phase();
        if(ph==StoryFlowPhase::milestone_intro || ph==StoryFlowPhase::pre_match) {
            const std::uint8_t next1=match.story.story_flow().current_stage();
            const std::uint8_t next0=next1>=1u && next1<=34u ? static_cast<std::uint8_t>(next1-1u) : std::uint8_t{0u};
            match.extras.set_selected_campaign_stage(next0);
            match.extras.mutable_campaign_loop().mutable_progress().campaign.current_stage=next0;
            if(apply_classic_frontend_stage_selection(next0,match.content,match.state)) {
                match.stats=ClassicMatchStats{};
                match.seen_story_cutscene=0;
                sync_telemetry_on_load(match);
                match.duel_cutin.sync_choreo_from_state(match.state,match.language);
                match.extras.push_highlight_frame(match.state,deterministic_ts ? 1700000000ULL : 0u);
                if(input)clear_classic_sdl_keys(match,*input);
            }
        } else if(ph==StoryFlowPhase::completed) {
            match.extras.mutable_campaign_loop().mutable_progress().campaign.completed=true;
            (void)match.extras.save_campaign_progress_if_configured();
        }
    }
    return handled;
}

void sdl_save_browser_apply_result(Match& match,ClassicSaveBrowserOverlay& browser,ClassicSaveBrowserResult res) {
    if(res==ClassicSaveBrowserResult::loaded) {
        load_classic_sdl_slot_cmsf(match,browser.cursor());
        sync_telemetry_on_load(match);
        match.duel_cutin.sync_choreo_from_state(match.state,match.language);
        if(!browser.status_message().empty())match.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,browser.status_message());
        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
    } else if(res==ClassicSaveBrowserResult::saved) {
        save_classic_sdl_slot_cmsf(match,browser.cursor());
        if(!browser.status_message().empty())match.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,browser.status_message());
        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
    } else if(res==ClassicSaveBrowserResult::deleted) {
        if(match.extras.has_save_directory()) {
            std::error_code ec;
            fs::remove(classic_sdl_slot_cmsf(match,browser.cursor()),ec);
        }
        if(!browser.status_message().empty())match.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,browser.status_message());
        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
    } else if(res==ClassicSaveBrowserResult::confirm_delete_pending) {
        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
    } else {
        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
    }
}

void dispatch_classic_sdl_gamepad_nav(Match& match,PracticeSdlInput& input,bool& redraw,
                                      ClassicNmiFrameAccumulator& nmi_timing,bool stopped,
                                      std::string& message,bool deterministic_ts,std::uint16_t pressed) {
    if(pressed==0u)return;
    const bool up=(pressed&gp_up)!=0u,dn=(pressed&gp_down)!=0u;
    const bool lf=(pressed&gp_left)!=0u,rt=(pressed&gp_right)!=0u;
    const bool ok=(pressed&gp_confirm)!=0u,no=(pressed&gp_cancel)!=0u;
    const bool st=(pressed&gp_pause)!=0u,ex=(pressed&gp_extra)!=0u;
    const bool tp=(pressed&gp_tab_prev)!=0u,tn=(pressed&gp_tab_next)!=0u;
    const bool sel_btn=(pressed&gp_select)!=0u;
    redraw=true;

    if(match.password_ui.mode!=ClassicPasswordOverlayMode::hidden) {
        if(sel_btn)cycle_classic_sdl_language(match);
        if(no) {
            match.password_ui.mode=ClassicPasswordOverlayMode::hidden;
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
        } else if(match.password_ui.mode==ClassicPasswordOverlayMode::display) {
            if(ok) {
                const auto kept=match.password_ui.encoded_symbols;
                open_classic_password_entry(match);
                match.password_ui.keyboard.symbols=kept;
                match.password_ui.entry_touched=true;
                ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
            }
        } else {
            if(lf||rt) {
                classic_step_password_symbols_gamepad(
                    match.password_ui.keyboard.symbols,match.password_ui.keyboard.caret,lf?-1:1,0);
                match.password_ui.entry_touched=true;
                ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
            } else if(up||dn) {
                classic_step_password_symbols_gamepad(
                    match.password_ui.keyboard.symbols,match.password_ui.keyboard.caret,0,up?1:-1);
                match.password_ui.entry_touched=true;
                match.password_ui.last_apply_accepted.reset();
                ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
            } else if(ok||st) {
                match.password_ui.entry_touched=true;
                if(submit_classic_password_symbols(match,match.password_ui.keyboard.symbols))
                    ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                else
                    ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
            }
        }
        return;
    }

    if(match.extras.stats_drawer().active()) {
        if(ex||sel_btn)cycle_classic_sdl_language(match);
        if(no||st){match.extras.mutable_stats_drawer().close();ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);}
        return;
    }
    if(match.extras.keybind_help().active()) {
        auto& help=match.extras.mutable_keybind_help();
        if(ex||sel_btn)cycle_classic_sdl_language(match);
        if(up||dn){help.move_cursor(up?-1:1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        else if(lf||tp){help.scroll_rows(-1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        else if(rt||tn){help.scroll_rows(1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        if(no||st){if(help.listening())help.cancel_listening();else help.close();ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);}
        else if(ok){help.begin_listening(match.language);ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);}
        return;
    }
    if(match.extras.replay_theater().active()) {
        auto& theater=match.extras.mutable_replay_theater();
        if(sel_btn)cycle_classic_sdl_language(match);
        if(no||st){
            if(auto live=match.extras.close_replay_theater()){match.state=*live;sync_classic_match_flow(match.state,match.flow);sync_classic_sdl_choreo_replay_theater(match);}
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
        } else if(ok){theater.toggle_play();if(theater.is_playing())ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);else ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        else if(lf){theater.step_frame(-1);sync_classic_sdl_choreo_replay_theater(match);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        else if(rt){theater.step_frame(1);sync_classic_sdl_choreo_replay_theater(match);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        else if(up||tp){theater.jump_bookmark_or_page(-1);sync_classic_sdl_choreo_replay_theater(match);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        else if(dn||tn){theater.jump_bookmark_or_page(1);sync_classic_sdl_choreo_replay_theater(match);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        else if(ex){theater.cycle_speed();match.extras.notify_replay_speed_changed(theater.speed_label(match.language),match.language);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        return;
    }
    if(match.extras.save_browser().active()) {
        auto& browser=match.extras.mutable_save_browser();
        if(sel_btn){cycle_classic_sdl_language(match);browser.refresh(match.extras,match.identity,match.language);}
        if(up){browser.move_cursor(-1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        if(dn){browser.move_cursor(1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        if(lf||rt){browser.toggle_action();ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        if(no||st){
            if(browser.delete_confirm_armed()){browser.cancel_delete_confirm();browser.set_status_message(L"");}
            else browser.close();
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
        } else if(ex) {
            sdl_save_browser_apply_result(match,browser,browser.delete_selected(match.extras,match.identity,match.language));
        } else if(ok) {
            sdl_save_browser_apply_result(match,browser,browser.confirm_selected(match.extras,match.state,match.identity,match.campaign_continue.campaign,match.language));
        }
        return;
    }
    if(match.extras.campaign_loop().intro_active()) {
        if(sel_btn)cycle_classic_sdl_language(match);
        else if(ex) {
            match.extras.cycle_difficulty(1);
            match.sp_runtime.set_difficulty(match.extras.difficulty().id);
            match.extras.mutable_campaign_loop().mutable_progress().difficulty_id=match.extras.difficulty().id;
            (void)match.extras.save_campaign_progress_if_configured();
            match.extras.notify_difficulty_cycled(match.language);
            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
        } else if(ok||st) {
            match.extras.mutable_campaign_loop().dismiss_intro_start_match();
            (void)match.story.begin_campaign_stage(resolve_classic_sdl_story_stage1(match),true);
            input.paused=false;match.extras.set_focus_loss_paused(false);
            clear_classic_sdl_keys(match,input);
            nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
            ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
            ClassicAudioEventRouter::play_whistle_kickoff(match.audio_mixer,&match.host_audio);
        } else if(no) {
            match.extras.mutable_campaign_loop().close_intro();
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
        }
        return;
    }
    if((match.flow.stage==ClassicMatchFlowStage::finished ||
        match.state.session.phase==FieldSessionPhase::match_result_pending) &&
       match.password_ui.mode==ClassicPasswordOverlayMode::hidden &&
       !match.story.active() && !match.extras.frontend_active()) {
        if(ok||st) {
            const auto pm=match.extras.step_post_match_result_flow(
                match.state,match.content,match.password_content,
                match.extras.difficulty().id,match.extras.save_directory(),match.flow.result_route,match.audio_mixer);
            if(pm.advanced_to_next_stage) {
                match.stats=ClassicMatchStats{};match.seen_story_cutscene=0;
                sync_telemetry_on_load(match);
                match.extras.push_highlight_frame(match.state,deterministic_ts ? 1700000000ULL : 0u);
                clear_classic_sdl_keys(match,input);
            } else if(pm.handled) {
                clear_classic_sdl_keys(match,input);
            }
        } else if(no && match.extras.post_match_flow_step()==ClassicPostMatchFlowStep::xp_levelup) {
            match.extras.reset_post_match_flow_step();
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
        }
        return;
    }
    if(match.extras.settings_card().active()) {
        auto& scard=match.extras.mutable_settings_card();
        if(sel_btn)cycle_classic_sdl_language(match);
        if(tp || tn) {
            match.settings_page=static_cast<std::uint8_t>(1u-match.settings_page);
            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
        } else if(no||st) {
            scard.close();
            bool ret_pause=false;
            (void)match.sp_runtime.nav_back(ret_pause);
            if(ret_pause)input.paused=true;
            if(match.extras.frontend_active() && match.extras.frontend_shell().current_screen()==agy::FrontEndScreen::SettingsMenu)
                (void)match.extras.handle_frontend_input(agy::NavInput::Cancel,match.language);
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
        } else if(match.settings_page==1u) {
            if(up||dn) {
                match.settings_gfx_cursor=static_cast<std::uint8_t>((match.settings_gfx_cursor+(up ? 3u : 1u))%4u);
                ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
            } else if(lf||rt) {
                if(handle_classic_sdl_settings_gfx_action(match,lf ? -1 : 1))
                    ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
            } else if(ok) {
                if(handle_classic_sdl_settings_gfx_action(match,0))
                    ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
            }
        } else if(up||dn){scard.move_cursor(up?-1:1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        else if(lf||rt){if(scard.adjust_or_activate(lf?-1:1,match.extras,match.audio_mixer,match.language)){sync_classic_sdl_sp_settings(match,true);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}}
        else if(ok){const auto row=scard.cursor();if(scard.adjust_or_activate(0,match.extras,match.audio_mixer,match.language)){sync_classic_sdl_sp_settings(match,true);match.sp_runtime.nav_apply_settings();if(row==7u)match.host_audio.play_test_chime_chiptune_fallback(match.audio_mixer);else ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);}}
        return;
    }
    if(match.extras.mod_browser().active()) {
        auto& mb=match.extras.mutable_mod_browser();
        if(sel_btn){cycle_classic_sdl_language(match);mb.scan(match.extras,match.mod_manager.mod_root(),match.language);}
        if(no||st) {
            mb.close();
            bool ret_pause=false;
            (void)match.sp_runtime.nav_back(ret_pause);
            if(match.extras.frontend_active() && match.extras.frontend_shell().current_screen()==agy::FrontEndScreen::ModManagerMenu)
                (void)match.extras.handle_frontend_input(agy::NavInput::Cancel,match.language);
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
        } else if(up||dn){mb.move_cursor(up?-1:1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
        else if(ok) {
            if(const auto* sel=mb.selected_entry()) {
                try {
                    match.mod_manager.load_mod_pack(sel->pack_dir,match.story,match.audio_mixer,match.extras,match.sprite_renderer);
                    attach_classic_mod_sprite_companion(sel->pack_dir,match.sprite_renderer,match.sprite_pack_path,true);
                    if(match.foundation.is_initialized()) {
                        std::string hr_err;
                        (void)attach_classic_mod_pack_with_showcase_glsl(match.foundation,sel->pack_dir,hr_err);
                        const bool rebirth_fx=match.extras.difficulty().id!=agy::DifficultyProfileId::original;
                        sync_classic_lighting_schedule_from_state(match.foundation,match.state,rebirth_fx);
                    }
                    match.sp_runtime.set_active_mod_pack(sel->pack_id,sel->pack_dir);
                    match.sp_runtime.nav_apply_mods();
                    mb.set_status_message(std::wstring(classic_ct2_pick(match.language,L"Activated: ",L"\u062A\u0645 \u062A\u0641\u0639\u064A\u0644: ",L"\u6709\u52B9\u5316: "))+match.mod_manager.active_mod_title(match.language));
                    if(match.mod_manager.has_scripts())(void)fire_classic_mod_hook(match,agy::ScriptHook::on_kickoff,classic_period_number(match.state,match.flow));
                    ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                } catch(const std::exception& err){const std::string msg=err.what();mb.set_status_message(std::wstring(msg.begin(),msg.end()));ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);}
            }
        } else if(ex) {
            match.mod_manager=ClassicHostModManager{};match.story=ClassicHostStoryController{};
            if(match.foundation.is_initialized())match.foundation.hot_reload_watcher().detach();
            (void)match.extras.set_shader_by_name("crisp_pixel");match.mod_hook_banner.reset();match.mod_banner_ticks=0u;
            match.sp_runtime.set_active_mod_pack("",fs::path{});
            match.sp_runtime.nav_apply_mods();
            mb.set_status_message(std::wstring(classic_ct2_pick(match.language,L"Mod cleared (Classic)",L"\u062A\u0645\u062A \u0625\u0632\u0627\u0644\u0629 \u0627\u0644\u0625\u0636\u0627\u0641\u0629 (\u0643\u0644\u0627\u0633\u064A\u0643\u064A)",L"MOD\u3092\u89E3\u9664\u3057\u307E\u3057\u305F")));
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
        }
        return;
    }
    if(match.extras.frontend_active()) {
        if(match.codex_open) {
            if(tp||lf){match.extras.cycle_selected_campaign_stage(-1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
            else if(tn||rt){match.extras.cycle_selected_campaign_stage(1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
            else if(ex){match.extras.cycle_difficulty(1);match.sp_runtime.set_difficulty(match.extras.difficulty().id);match.extras.notify_difficulty_cycled(match.language);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);}
            else if(sel_btn){cycle_classic_sdl_language(match);}
            else if(no||st){match.codex_open=false;ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);}
            return;
        }
        const auto& shell=match.extras.frontend_shell();
        const bool stage_row=(shell.current_screen()==agy::FrontEndScreen::TitleScreen ||
            (shell.current_screen()==agy::FrontEndScreen::CampaignMenu && shell.focused_index()==0u));
        if(tp||(stage_row&&lf)){match.extras.cycle_selected_campaign_stage(-1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);return;}
        if(tn||(stage_row&&rt)){match.extras.cycle_selected_campaign_stage(1);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);return;}
        if(ex){match.extras.cycle_difficulty(1);match.sp_runtime.set_difficulty(match.extras.difficulty().id);match.extras.notify_difficulty_cycled(match.language);ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);return;}
        if(sel_btn){cycle_classic_sdl_language(match);return;}
        std::optional<agy::NavInput> nav;
        if(up)nav=agy::NavInput::Up;
        else if(dn)nav=agy::NavInput::Down;
        else if(lf)nav=agy::NavInput::Left;
        else if(rt)nav=agy::NavInput::Right;
        else if(ok||st)nav=agy::NavInput::Confirm;
        else if(no)nav=agy::NavInput::Cancel;
        if(nav) {
            const auto prev_screen=match.extras.frontend_shell().current_screen();
            const auto act=match.extras.handle_frontend_input(*nav,match.language);
            const auto next_screen=match.extras.frontend_shell().current_screen();
            if(*nav==agy::NavInput::Confirm)ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
            else if(*nav==agy::NavInput::Cancel)ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
            else ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
            if(act.kind==agy::ShellActionKind::ExitApplication)input.running=false;
            else if(act.kind==agy::ShellActionKind::OpenPasswordEntry && match.password_content){match.extras.close_frontend_shell();open_classic_password_entry(match);}
            else if(act.kind==agy::ShellActionKind::StartNewCampaign || act.kind==agy::ShellActionKind::LaunchExhibitionMatch) {
                if(apply_classic_frontend_stage_selection(match.extras.selected_campaign_stage(),match.content,match.state)) {
                    match.stats=ClassicMatchStats{};match.seen_story_cutscene=0;sync_telemetry_on_load(match);
                    match.extras.push_highlight_frame(match.state,deterministic_ts ? 1700000000ULL : 0u);
                    match.live_frame_index=0u;
                    match.sp_runtime.on_match_started(match.state,match.language);
                    match.sp_runtime.nav_sync_match_play();
                    if(act.kind==agy::ShellActionKind::StartNewCampaign) {
                        match.extras.mutable_campaign_loop().open_pre_match_intro(
                            match.extras.selected_campaign_stage(),match.extras.difficulty().id,match.extras.save_directory());
                    }
                }
            } else if(act.kind==agy::ShellActionKind::ContinueCampaignSlot && match.extras.has_save_directory()) {
                const std::wstring qmsg=match.extras.quick_load_slot(act.payload_index,match.state,match.identity,match.language);
                load_classic_sdl_slot_cmsf(match,static_cast<std::size_t>(act.payload_index));
                sync_telemetry_on_load(match);
                match.duel_cutin.sync_choreo_from_state(match.state,match.language);
                if(!qmsg.empty()) {
                    match.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,qmsg);
                    ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                } else {
                    ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                }
            } else if(act.kind==agy::ShellActionKind::ToggleModPack ||
                      (prev_screen!=agy::FrontEndScreen::ModManagerMenu && next_screen==agy::FrontEndScreen::ModManagerMenu)) {
                match.sp_runtime.nav_enter_mods(false);
                match.extras.mutable_mod_browser().open(match.extras,match.mod_manager.mod_root(),match.language);
            } else if(prev_screen!=agy::FrontEndScreen::SettingsMenu && next_screen==agy::FrontEndScreen::SettingsMenu) {
                match.sp_runtime.nav_enter_settings(false);
                match.settings_page=0u;match.settings_gfx_cursor=0u;match.extras.mutable_settings_card().open();
            }
        }
        return;
    }
    if(match.extras.preview_story_cutscene()) {
        if(ok) {
            (void)match.extras.advance_story_cutscene_page(match.story,match.flow);
            ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
            return;
        }
        if(no||st) {
            match.extras.close_story_cutscene();
            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
            return;
        }
    }
    if(match.story.active()) {
        if(ex){(void)handle_classic_sdl_story_action(match,ClassicStoryActionInput::toggle_auto,&input,deterministic_ts);return;}
        if(tn){(void)handle_classic_sdl_story_action(match,ClassicStoryActionInput::cycle_speed,&input,deterministic_ts);return;}
        if(ok){(void)handle_classic_sdl_story_action(match,ClassicStoryActionInput::confirm,&input,deterministic_ts);return;}
        if(no){(void)handle_classic_sdl_story_action(match,ClassicStoryActionInput::skip_scene,&input,deterministic_ts);return;}
        if(up||lf){(void)handle_classic_sdl_story_action(match,ClassicStoryActionInput::choice_prev,&input,deterministic_ts);return;}
        if(dn||rt){(void)handle_classic_sdl_story_action(match,ClassicStoryActionInput::choice_next,&input,deterministic_ts);return;}
        if(st && !stopped){input.toggle_pause();clear_classic_sdl_keys(match,input);nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());}
        return;
    }
    if(tactics_active(match)) {
        if(tp){step_classic_sdl_tactics_tab(match,-1,false);return;}
        if(tn){step_classic_sdl_tactics_tab(match,1,false);return;}
        std::uint8_t mask=0u;
        if(rt)mask|=1u;if(lf)mask|=2u;if(dn)mask|=4u;if(up)mask|=8u;
        if(no)mask|=64u;if(ok)mask|=128u;
        if(mask)handle_classic_tactics_input(match,mask);
        if(st && !stopped){input.toggle_pause();clear_classic_sdl_keys(match,input);nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());}
        return;
    }
    if(input.paused && !stopped) {
        if(up) {
            match.pause_menu_cursor=static_cast<std::uint8_t>((match.pause_menu_cursor+4u)%6u);
            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
            return;
        }
        if(dn) {
            match.pause_menu_cursor=static_cast<std::uint8_t>((match.pause_menu_cursor+2u)%6u);
            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
            return;
        }
        if(lf || rt) {
            match.pause_menu_cursor=static_cast<std::uint8_t>(match.pause_menu_cursor^1u);
            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
            return;
        }
        if(st || (ok && (match.extras.focus_loss_paused() || match.pause_menu_cursor==0u))) {
            input.paused=false;
            match.extras.set_focus_loss_paused(false);
            clear_classic_sdl_keys(match,input);
            nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
            ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
            message.clear();
            return;
        }
        if(ok) {
            switch(static_cast<ClassicPauseMenuActionId>(match.pause_menu_cursor)) {
            case ClassicPauseMenuActionId::tactics_subs:
                match.tactics_overlay=true;
                sync_tactics_ui_from_session(match);
                input.paused=false;
                match.extras.set_focus_loss_paused(false);
                clear_classic_sdl_keys(match,input);
                nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
                break;
            case ClassicPauseMenuActionId::save_load:
                match.extras.mutable_keybind_help().close();
                match.extras.mutable_stats_drawer().close();
                match.extras.mutable_settings_card().close();
                match.extras.mutable_save_browser().open(match.extras,match.identity,match.language);
                break;
            case ClassicPauseMenuActionId::settings_audio:
                match.extras.mutable_save_browser().close();
                match.extras.mutable_keybind_help().close();
                match.extras.mutable_stats_drawer().close();
                match.settings_page=0u;match.settings_gfx_cursor=0u;match.extras.mutable_settings_card().open();
                break;
            case ClassicPauseMenuActionId::controls_help:
                match.extras.mutable_save_browser().close();
                match.extras.mutable_stats_drawer().close();
                match.extras.mutable_settings_card().close();
                match.extras.mutable_keybind_help().open();
                break;
            case ClassicPauseMenuActionId::return_title:
                match.extras.return_to_frontend_title(
                    input.paused,match.preview_pause_menu,match.language);
                clear_classic_sdl_keys(match,input);
                break;
            case ClassicPauseMenuActionId::resume:
            default:
                input.paused=false;
                match.extras.set_focus_loss_paused(false);
                clear_classic_sdl_keys(match,input);
                nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
                break;
            }
            ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
            message.clear();
        }
    }
}

int play(const Options& options,Match& match) {
    MatchDisplaySize size{match.display_width,height};
    SDL_Rect available{};
    if(SDL_GetDisplayUsableBounds(0,&available)==0)size=fit_match_display(size,{available.w,available.h});
    const auto replay=match.playback ? &*match.playback : nullptr;
    ClassicSdlGlContext gl_ctx{};
    if(!options.render &&
       (options.foundation.renderer_mode==ClassicFoundationRendererMode::gl ||
        options.foundation.renderer_mode==ClassicFoundationRendererMode::auto_select) &&
       match.foundation.active_backend_kind()!=RenderBackendKind::opengl_33_core) {
        if(gl_ctx.try_create(true) && gl_ctx.make_current()) {
            match.foundation.shutdown();
            init_classic_sdl_foundation(match,options);
        }
    }
    const Uint32 win_flags=SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (options.capture_live_bmp ? SDL_WINDOW_HIDDEN : 0u);
    SdlPtr<SDL_Window,SDL_DestroyWindow> window(SDL_CreateWindow(replay ? "Classic Replay" : "Classic development match",SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,size.width,size.height,win_flags),SDL_DestroyWindow);
    if(!window)throw std::runtime_error(SDL_GetError());
    SdlPtr<SDL_Renderer,SDL_DestroyRenderer> renderer(SDL_CreateRenderer(window.get(),-1,0),SDL_DestroyRenderer);
    if(!renderer || SDL_RenderSetLogicalSize(renderer.get(),match.display_width,height)!=0)throw std::runtime_error(SDL_GetError());
    std::optional<ClassicMatchRecording> recording;
    if(options.record)recording.emplace(*options.record,match.state,match.identity);
    PracticeSdlInput input;
    input.paused=!options.capture_live_bmp;
    if(options.capture_live_bmp && match.sprite_anim_tick==0u)match.sprite_anim_tick=8u;
    input.set_socd(match.socd);
    SdlPtr<SDL_GameController,SDL_GameControllerClose> controller(nullptr,SDL_GameControllerClose);
    for(int idx=0;idx<SDL_NumJoysticks() && !controller;++idx) {
        if(SDL_IsGameController(idx)) {
            controller.reset(SDL_GameControllerOpen(idx));
            if(controller)input.select_controller(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller.get())));
        }
    }
    ClassicSdlRenderCache ui_cache{};
    SDL_AudioDeviceID audio_device=0;
    if(!match.no_audio && (SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO)!=0) {
        SDL_AudioSpec want{};
        want.freq=static_cast<int>(match.audio_mixer.sample_rate());
        want.format=AUDIO_S16SYS;
        want.channels=2;
        want.samples=1024;
        SDL_AudioSpec have{};
        audio_device=SDL_OpenAudioDevice(nullptr,0,&want,&have,0);
        if(audio_device!=0) {
            sync_classic_sdl_audio(match,match.view_state(),std::nullopt);
            SDL_PauseAudioDevice(audio_device,0);
        }
    }
    struct AudioCloser {
        SDL_AudioDeviceID id;
        ~AudioCloser(){if(id!=0)SDL_CloseAudioDevice(id);}
    } audio_guard{audio_device};
    std::vector<std::int16_t> audio_pcm{};
    bool stopped=false,redraw=true;
    std::string message;
    std::uint16_t sdl_btn_nav=0u,sdl_stick_nav=0u;
    ClassicNmiFrameAccumulator nmi_timing{};
    nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
    auto last_frame_ts=Clock::now();
    while(input.running) {
        SDL_Event event;
        input.begin_event_batch();
        while(SDL_PollEvent(&event)) {
            if(event.type==SDL_WINDOWEVENT && !replay && !stopped) {
                if((event.window.event==SDL_WINDOWEVENT_FOCUS_LOST || event.window.event==SDL_WINDOWEVENT_MINIMIZED) && !input.paused) {
                    match.extras.set_focus_loss_paused(true);
                    sdl_btn_nav=0u;sdl_stick_nav=0u;
                    match.extras.gamepad_nav().reset();
                }
            }
            if(event.type==SDL_MOUSEBUTTONDOWN && event.button.button==SDL_BUTTON_LEFT &&
               !replay && !stopped && input.paused && match.extras.focus_loss_paused() &&
               !match.extras.frontend_active() && !match.extras.campaign_loop().intro_active() &&
               !match.extras.save_browser().active() && !match.extras.mod_browser().active() &&
               !match.extras.settings_card().active() && !match.extras.keybind_help().active() &&
               !match.extras.stats_drawer().active() && !match.extras.replay_theater().active() &&
               match.password_ui.mode==ClassicPasswordOverlayMode::hidden) {
                input.paused=false;
                match.extras.set_focus_loss_paused(false);
                clear_classic_sdl_keys(match,input);
                nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
                message.clear();
                redraw=true;
                continue;
            }
            if(event.type==SDL_CONTROLLERDEVICEADDED && !controller && SDL_IsGameController(event.cdevice.which)) {
                controller.reset(SDL_GameControllerOpen(event.cdevice.which));
                if(controller)input.select_controller(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller.get())));
            } else if(event.type==SDL_CONTROLLERDEVICEREMOVED && controller) {
                const auto current_id=SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller.get()));
                if(event.cdevice.which==current_id) {
                    input.select_controller(std::nullopt);
                    controller.reset();
                    for(int idx=0;idx<SDL_NumJoysticks() && !controller;++idx) {
                        if(SDL_IsGameController(idx)) {
                            controller.reset(SDL_GameControllerOpen(idx));
                            if(controller)input.select_controller(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller.get())));
                        }
                    }
                }
            }
            if(!replay && event.type==SDL_KEYUP) {
                classic_sdl_key_update(match,sdl_scancode_to_vk(event.key.keysym.scancode),false);
            }
            if(!replay && event.type==SDL_KEYDOWN && !event.key.repeat && input.active()) {
                const auto sc=event.key.keysym.scancode;
                if(sc==SDL_SCANCODE_F1) {
                    match.extras.mutable_save_browser().close();
                    match.extras.mutable_stats_drawer().close();
                    match.extras.mutable_settings_card().close();
                    if(auto live=match.extras.close_replay_theater()) {
                        match.state=*live;
                        sync_classic_match_flow(match.state,match.flow);
                        sync_classic_sdl_choreo_replay_theater(match);
                    }
                    match.extras.mutable_keybind_help().toggle();
                    clear_classic_sdl_keys(match,input);
                    if(match.extras.keybind_help().active())ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    else ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    redraw=true;
                    continue;
                }
                if(sc==SDL_SCANCODE_F12) {
                    match.extras.mutable_save_browser().close();
                    match.extras.mutable_keybind_help().close();
                    match.extras.mutable_settings_card().close();
                    if(auto live=match.extras.close_replay_theater()) {
                        match.state=*live;
                        sync_classic_match_flow(match.state,match.flow);
                        sync_classic_sdl_choreo_replay_theater(match);
                    }
                    match.extras.mutable_stats_drawer().toggle();
                    clear_classic_sdl_keys(match,input);
                    if(match.extras.stats_drawer().active())ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    else ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    redraw=true;
                    continue;
                }
                if(sc==SDL_SCANCODE_F11) {
                    match.extras.mutable_save_browser().close();
                    match.extras.mutable_keybind_help().close();
                    match.extras.mutable_stats_drawer().close();
                    match.extras.mutable_settings_card().close();
                    if(auto live=match.extras.toggle_replay_theater(match.state,match.language)) {
                        match.state=*live;
                        match.sp_runtime.stop_highlight_playback();
                        sync_classic_match_flow(match.state,match.flow);
                        sync_classic_sdl_choreo_replay_theater(match);
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else {
                        clear_classic_sdl_keys(match,input);
                        sync_classic_sdl_choreo_replay_theater(match);
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    }
                    redraw=true;
                    continue;
                }
                if(match.sp_runtime.achievements_gallery_active()) {
                    const auto g_vk=sdl_scancode_to_vk(sc);
                    if(sc==SDL_SCANCODE_F2) {
                        cycle_classic_sdl_language(match);
                    } else if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN ||
                              sc==SDL_SCANCODE_PAGEUP || sc==SDL_SCANCODE_PAGEDOWN) {
                        match.sp_runtime.scroll_achievements_gallery(
                            (sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_PAGEUP) ? -1 : 1);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_ESCAPE || sc==SDL_SCANCODE_BACKSPACE || sc==SDL_SCANCODE_X ||
                              sc==SDL_SCANCODE_U || sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_KP_ENTER ||
                              (g_vk!=0u && g_vk==match.extras.custom_keybinds().cancel_vk)) {
                        match.sp_runtime.close_achievements_gallery();
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    }
                    redraw=true;
                    continue;
                }
                if(match.extras.stats_drawer().active()) {
                    if(sc==SDL_SCANCODE_F2) {
                        cycle_classic_sdl_language(match);
                    } else if(sc==SDL_SCANCODE_ESCAPE) {
                        match.extras.mutable_stats_drawer().close();
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    }
                    redraw=true;
                    continue;
                }
                if(match.extras.keybind_help().active()) {
                    auto& help=match.extras.mutable_keybind_help();
                    if(sc==SDL_SCANCODE_F2) {
                        cycle_classic_sdl_language(match);
                    } else if(help.listening()) {
                        if(sc==SDL_SCANCODE_ESCAPE) {
                            help.cancel_listening();
                            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                        } else {
                            const auto vk=sdl_scancode_to_vk(sc);
                            if(help.handle_listen_key(vk,match.extras,match.input_map,match.language)) {
                                clear_classic_sdl_keys(match,input);
                                ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            } else {
                                ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                            }
                        }
                    } else if(sc==SDL_SCANCODE_ESCAPE) {
                        help.close();
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN) {
                        help.move_cursor(sc==SDL_SCANCODE_UP ? -1 : 1);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_PAGEUP || sc==SDL_SCANCODE_LEFT ||
                              sc==SDL_SCANCODE_PAGEDOWN || sc==SDL_SCANCODE_RIGHT) {
                        help.scroll_rows((sc==SDL_SCANCODE_PAGEUP || sc==SDL_SCANCODE_LEFT) ? -1 : 1);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_HOME || sc==SDL_SCANCODE_END) {
                        if(sc==SDL_SCANCODE_HOME)help.scroll_home();else help.scroll_end();
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_KP_ENTER || sc==SDL_SCANCODE_R) {
                        help.begin_listening(match.language);
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_A) {
                        help.close();
                        match.settings_page=0u;match.settings_gfx_cursor=0u;match.extras.mutable_settings_card().open();
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_DELETE || sc==SDL_SCANCODE_BACKSPACE) {
                        help.reset_to_defaults(match.extras,match.input_map,match.language);
                        clear_classic_sdl_keys(match,input);
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    }
                    redraw=true;
                    continue;
                }
                if(match.extras.replay_theater().active()) {
                    auto& rt=match.extras.mutable_replay_theater();
                    if(sc==SDL_SCANCODE_F2) {
                        cycle_classic_sdl_language(match);
                    } else if(sc==SDL_SCANCODE_ESCAPE) {
                        if(auto live=match.extras.close_replay_theater()) {
                            match.state=*live;
                            match.sp_runtime.stop_highlight_playback();
                            sync_classic_match_flow(match.state,match.flow);
                            sync_classic_sdl_choreo_replay_theater(match);
                        }
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_SPACE || sc==SDL_SCANCODE_Z || sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_KP_ENTER) {
                        rt.toggle_play();
                        if(rt.is_playing())ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                        else ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_LEFTBRACKET || sc==SDL_SCANCODE_COMMA) {
                        rt.step_frame(-1);
                        sync_classic_sdl_choreo_replay_theater(match);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_RIGHT || sc==SDL_SCANCODE_RIGHTBRACKET || sc==SDL_SCANCODE_PERIOD) {
                        rt.step_frame(1);
                        sync_classic_sdl_choreo_replay_theater(match);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_PAGEUP || sc==SDL_SCANCODE_UP) {
                        rt.jump_bookmark_or_page(-1);
                        sync_classic_sdl_choreo_replay_theater(match);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_PAGEDOWN || sc==SDL_SCANCODE_DOWN) {
                        rt.jump_bookmark_or_page(1);
                        sync_classic_sdl_choreo_replay_theater(match);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_J || sc==SDL_SCANCODE_K) {
                        const int gdir=(sc==SDL_SCANCODE_J) ? -1 : 1;
                        const bool jumped=rt.jump_goal_bookmark(gdir,match.language);
                        sync_classic_sdl_choreo_replay_theater(match);
                        match.extras.notify_replay_goal_jump(jumped,rt.goal_bookmark_count(),match.language);
                        if(jumped)ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                        else ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_TAB || sc==SDL_SCANCODE_R) {
                        rt.cycle_speed();
                        match.extras.notify_replay_speed_changed(rt.speed_label(match.language),match.language);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_G) {
                        match.extras.mutable_audio_settings().auto_replay_on_goal =
                            !match.extras.audio_settings().auto_replay_on_goal;
                        (void)match.extras.save_audio_settings_if_configured();
                        match.extras.notify_auto_replay_toggled(
                            match.extras.audio_settings().auto_replay_on_goal,match.language);
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_E || sc==SDL_SCANCODE_S) {
                        if(rt.export_clip(match.extras,match.identity,match.language))ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                        else ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    }
                    redraw=true;
                    continue;
                }
                if(sc==SDL_SCANCODE_F10) {
                    if((event.key.keysym.mod & KMOD_SHIFT)!=0) {
                        match.perf_hud_visible=!match.perf_hud_visible;
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                        redraw=true;
                        continue;
                    }
                    match.extras.mutable_keybind_help().close();
                    match.extras.mutable_stats_drawer().close();
                    match.extras.mutable_settings_card().close();
                    if(auto live=match.extras.close_replay_theater()) {
                        match.state=*live;
                        sync_classic_match_flow(match.state,match.flow);
                        sync_classic_sdl_choreo_replay_theater(match);
                    }
                    match.extras.mutable_save_browser().toggle(match.extras,match.identity,match.language);
                    if(match.extras.save_browser().active()) {
                        input.clear();
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    } else {
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    }
                    redraw=true;
                    continue;
                }
                if(match.extras.save_browser().active()) {
                    auto& browser=match.extras.mutable_save_browser();
                    if(sc==SDL_SCANCODE_F2) {
                        cycle_classic_sdl_language(match);
                        browser.refresh(match.extras,match.identity,match.language);
                    } else if(sc==SDL_SCANCODE_ESCAPE) {
                        if(browser.delete_confirm_armed()) {
                            browser.cancel_delete_confirm();
                            browser.set_status_message(L"");
                        } else {
                            browser.close();
                        }
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_DELETE || sc==SDL_SCANCODE_BACKSPACE) {
                        sdl_save_browser_apply_result(match,browser,browser.delete_selected(match.extras,match.identity,match.language));
                    } else if(sc==SDL_SCANCODE_UP) {
                        browser.move_cursor(-1);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_DOWN) {
                        browser.move_cursor(1);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) {
                        browser.toggle_action();
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(sc==SDL_SCANCODE_S) {
                        sdl_save_browser_apply_result(match,browser,browser.save_selected(match.extras,match.state,match.identity,match.campaign_continue.campaign,match.language));
                    } else if(sc==SDL_SCANCODE_L) {
                        sdl_save_browser_apply_result(match,browser,browser.load_selected(match.extras,match.state,match.identity,match.language));
                    } else if(sc==SDL_SCANCODE_Z || sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_KP_ENTER) {
                        sdl_save_browser_apply_result(match,browser,browser.confirm_selected(match.extras,match.state,match.identity,match.campaign_continue.campaign,match.language));
                    }
                    redraw=true;
                    continue;
                }
            }
            const auto was_paused=input.paused;
            const bool is_ctrl_ev=(event.type==SDL_CONTROLLERBUTTONDOWN || event.type==SDL_CONTROLLERBUTTONUP || event.type==SDL_CONTROLLERAXISMOTION);
            const bool overlay_nav=!replay && classic_sdl_overlay_nav_active(match,input);
            if(is_ctrl_ev && !replay && !stopped) {
                if(event.type==SDL_CONTROLLERBUTTONDOWN || event.type==SDL_CONTROLLERBUTTONUP) {
                    const bool down=(event.type==SDL_CONTROLLERBUTTONDOWN);
                    std::uint16_t bit=0u;
                    switch(event.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_DPAD_UP: bit=gp_up; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: bit=gp_down; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: bit=gp_left; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: bit=gp_right; break;
                    case SDL_CONTROLLER_BUTTON_A: bit=gp_confirm; break;
                    case SDL_CONTROLLER_BUTTON_B:
                    case SDL_CONTROLLER_BUTTON_X: bit=gp_cancel; break;
                    case SDL_CONTROLLER_BUTTON_START: bit=gp_pause; break;
                    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: bit=gp_tab_prev; break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: bit=gp_tab_next; break;
                    case SDL_CONTROLLER_BUTTON_Y: bit=gp_extra; break;
                    case SDL_CONTROLLER_BUTTON_BACK: bit=gp_select; break;
                    default: break;
                    }
                    if(bit!=0u) {
                        if(down)sdl_btn_nav|=bit;
                        else sdl_btn_nav&=static_cast<std::uint16_t>(~bit);
                    }
                } else if(event.type==SDL_CONTROLLERAXISMOTION) {
                    if(event.caxis.axis==SDL_CONTROLLER_AXIS_LEFTX) {
                        sdl_stick_nav&=static_cast<std::uint16_t>(~(gp_left|gp_right));
                        if(event.caxis.value<=-16000)sdl_stick_nav|=gp_left;
                        else if(event.caxis.value>=16000)sdl_stick_nav|=gp_right;
                    } else if(event.caxis.axis==SDL_CONTROLLER_AXIS_LEFTY) {
                        sdl_stick_nav&=static_cast<std::uint16_t>(~(gp_up|gp_down));
                        if(event.caxis.value<=-16000)sdl_stick_nav|=gp_up;
                        else if(event.caxis.value>=16000)sdl_stick_nav|=gp_down;
                    }
                }
            }
            if(replay || (event.type!=SDL_KEYDOWN && event.type!=SDL_KEYUP && !(overlay_nav && is_ctrl_ev))) {
                SDL_Event routed=event;
                if(!replay && (routed.type==SDL_CONTROLLERBUTTONDOWN || routed.type==SDL_CONTROLLERBUTTONUP) &&
                   routed.cbutton.button==SDL_CONTROLLER_BUTTON_X) {
                    routed.cbutton.button=SDL_CONTROLLER_BUTTON_B;
                }
                input.handle(routed,!stopped && !replay);
            }
            if(input.paused!=was_paused) {
                nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
                if(!input.paused)match.extras.set_focus_loss_paused(false);
                if(!stopped)message.clear();
            }
            if(replay) {
                if(!input.active())replay->pause();
                else if(event.type==SDL_KEYDOWN) {
                    const auto command=playback_control(event.key.keysym.scancode);
                    if(command && !(event.key.repeat && *command==PlaybackControl::toggle)) {
                        replay->control(*command);
                        sync_classic_match_flow(match.view_state(),match.flow);
                        nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
                    }
                }
            } else if(event.type==SDL_KEYDOWN && !event.key.repeat && input.active()) {
                const auto scancode=event.key.keysym.scancode;
                const auto vk=sdl_scancode_to_vk(scancode);
                const auto& kb=match.extras.custom_keybinds();
                if(match.password_ui.mode!=ClassicPasswordOverlayMode::hidden) {
                    if(scancode==SDL_SCANCODE_ESCAPE) {
                        match.password_ui.mode=ClassicPasswordOverlayMode::hidden;
                        match.password_ui.status_text.clear();
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                        redraw=true;
                        continue;
                    }
                    if((event.key.keysym.mod & KMOD_CTRL)!=0 && scancode==SDL_SCANCODE_C) {
                        const auto& syms=(match.password_ui.mode==ClassicPasswordOverlayMode::display)
                            ? match.password_ui.encoded_symbols : match.password_ui.keyboard.symbols;
                        const std::string ascii=classic_format_password_ascii(syms);
                        if(SDL_SetClipboardText(ascii.c_str())==0) {
                            match.extras.notify_password_feedback(
                                ClassicHostOfflineExtras::PasswordFeedbackKind::copied_ok,
                                std::nullopt,match.language);
                            ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                        } else {
                            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                        }
                        redraw=true;
                        continue;
                    }
                    if((event.key.keysym.mod & KMOD_CTRL)!=0 && scancode==SDL_SCANCODE_V) {
                        char* clip=SDL_GetClipboardText();
                        std::vector<std::uint8_t> parsed;
                        const bool ok_paste=clip!=nullptr &&
                            classic_parse_password_input_partial(clip,parsed) && !parsed.empty();
                        if(clip!=nullptr)SDL_free(clip);
                        if(ok_paste) {
                            match.password_ui.mode=ClassicPasswordOverlayMode::entry;
                            match.password_ui.keyboard=ClassicOriginalPasswordKeyboard{};
                            const std::size_t ncopy=std::min<std::size_t>(parsed.size(),18u);
                            for(std::size_t i=0u;i<ncopy;++i) {
                                match.password_ui.keyboard.symbols[i]=parsed[i];
                            }
                            match.password_ui.keyboard.caret=static_cast<std::uint8_t>(
                                ncopy<18u ? ncopy : 17u);
                            match.password_ui.entry_touched=true;
                            match.password_ui.last_apply_accepted.reset();
                            match.password_ui.status_text.clear();
                            match.extras.notify_password_feedback(
                                ClassicHostOfflineExtras::PasswordFeedbackKind::pasted_ok,
                                std::nullopt,match.language);
                            ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                        } else {
                            match.extras.notify_password_feedback(
                                ClassicHostOfflineExtras::PasswordFeedbackKind::clipboard_invalid,
                                std::nullopt,match.language);
                            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                        }
                        redraw=true;
                        continue;
                    }
                }
                if(scancode==SDL_SCANCODE_J && (event.key.keysym.mod & KMOD_CTRL)!=0) {
                    fs::path out_path;
                    if(match.extras.has_save_directory()) {
                        out_path=(*match.extras.save_directory())/"live_scene_snapshot.json";
                    } else if(!match.user_config_path.empty() && match.user_config_path.has_parent_path()) {
                        out_path=match.user_config_path.parent_path()/"live_scene_snapshot.json";
                    } else {
                        const auto env=capture_host_pc_discovery_environment("captain-classic-sdl");
                        out_path=resolve_classic_config_storage_path(env).config_dir/"live_scene_snapshot.json";
                    }
                    const auto jopts=build_classic_sdl_snapshot_json_opts(match);
                    const ClassicSpritePackRenderer* spr=match.sprite_renderer ? &*match.sprite_renderer : nullptr;
                    if(write_classic_live_scene_snapshot_json_atomic(out_path,match.view_state(),jopts,spr)) {
                        std::wstring msg(classic_ct2_pick(match.language,
                            L"Saved scene JSON: ",
                            L"\u062A\u0645 \u062D\u0641\u0638 \u0644\u0642\u0637\u0629 JSON: ",
                            L"\u30B7\u30FC\u30F3JSON\u4FDD\u5B58: "));
                        append_wide_from_utf8_lossy(msg,out_path.filename().u8string());
                        match.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,msg);
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    } else {
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    }
                    redraw=true;
                    continue;
                }
                if(scancode==SDL_SCANCODE_V && (event.key.keysym.mod & KMOD_CTRL)!=0) {
                    match.ct2_cinematic_enabled=!match.ct2_cinematic_enabled;
                    if(!match.ct2_cinematic_enabled) {
                        match.ct2_preview_scene=ClassicCt2SceneKind::none;
                        match.ct2_beat.reset();
                    }
                    match.user_config.ct2_split_view_default=match.ct2_cinematic_enabled;
                    (void)persist_classic_sdl_user_config(match);
                    const std::wstring msg(match.ct2_cinematic_enabled
                        ? classic_ct2_pick(match.language,L"CT2 Split View: ON (F8)",L"\u0639\u0631\u0636 CT2 \u0627\u0644\u0645\u0642\u0633\u0651\u0645: \u0645\u0641\u0639\u0651\u0644 (F8)",L"CT2\u5206\u5272\u8868\u793A: ON (F8)")
                        : classic_ct2_pick(match.language,L"Top-Down Tactical Pitch: ON (F8)",L"\u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u062A\u0643\u062A\u064A\u0643\u064A \u0627\u0644\u0639\u0644\u0648\u064A: \u0645\u0641\u0639\u0651\u0644 (F8)",L"\u4FEF\u77B0\u30BF\u30AF\u30C6\u30A3\u30AB\u30EB\u8868\u793A: ON (F8)"));
                    match.extras.trigger_action_toast(ClassicEventToastKind::shader_switched,msg);
                    ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    redraw=true;
                    continue;
                }
                if(scancode==SDL_SCANCODE_M && match.password_ui.mode!=ClassicPasswordOverlayMode::entry &&
                   kb.confirm_vk!='M' && kb.cancel_vk!='M' && kb.tactics_vk!='M' &&
                   kb.password_vk!='M' && kb.pause_vk!='M' && kb.speed_tab_vk!='M') {
                    ClassicHostAudioEngine::toggle_mute_with_feedback(match.audio_mixer,match.host_audio);
                    match.extras.mutable_audio_settings().muted=match.audio_mixer.is_muted();
                    (void)match.extras.save_audio_settings_if_configured();
                    sync_classic_sdl_sp_settings(match,true);
                    match.extras.notify_audio_toggled(match.audio_mixer.is_muted(),match.language);
                    redraw=true;
                    continue;
                }
                if(match.extras.campaign_loop().intro_active()) {
                    if(scancode==SDL_SCANCODE_F2) {
                        cycle_classic_sdl_language(match);
                    } else if(scancode==SDL_SCANCODE_D) {
                        match.extras.cycle_difficulty(1);
                        match.sp_runtime.set_difficulty(match.extras.difficulty().id);
                        match.extras.mutable_campaign_loop().mutable_progress().difficulty_id=match.extras.difficulty().id;
                        (void)match.extras.save_campaign_progress_if_configured();
                        match.extras.notify_difficulty_cycled(match.language);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                              scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER) {
                        match.extras.mutable_campaign_loop().dismiss_intro_start_match();
                        (void)match.story.begin_campaign_stage(resolve_classic_sdl_story_stage1(match),true);
                        input.paused=false;
                        clear_classic_sdl_keys(match,input);
                        nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                        ClassicAudioEventRouter::play_whistle_kickoff(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_ESCAPE || scancode==SDL_SCANCODE_X ||
                              (vk!=0u && vk==kb.cancel_vk)) {
                        match.extras.mutable_campaign_loop().close_intro();
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    }
                    redraw=true;
                    continue;
                }
                if((match.flow.stage==ClassicMatchFlowStage::finished ||
                    match.state.session.phase==FieldSessionPhase::match_result_pending) &&
                   match.password_ui.mode==ClassicPasswordOverlayMode::hidden &&
                   !match.story.active() && !match.extras.frontend_active() &&
                   !match.extras.save_browser().active()) {
                    if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                       scancode==SDL_SCANCODE_N || scancode==SDL_SCANCODE_RETURN ||
                       scancode==SDL_SCANCODE_KP_ENTER) {
                        const auto pm=match.extras.step_post_match_result_flow(
                            match.state,match.content,match.password_content,
                            match.extras.difficulty().id,match.extras.save_directory(),
                            match.flow.result_route,match.audio_mixer);
                        if(pm.advanced_to_next_stage) {
                            match.stats=ClassicMatchStats{};
                            match.seen_story_cutscene=0;
                            sync_telemetry_on_load(match);
                            match.extras.push_highlight_frame(match.state, options.render ? 1700000000ULL : 0u);
                            match.live_frame_index=0u;
                            match.sp_runtime.on_match_started(match.state,match.language);
                            clear_classic_sdl_keys(match,input);
                            redraw=true;
                            continue;
                        }
                        if(pm.handled) {
                            clear_classic_sdl_keys(match,input);
                            redraw=true;
                            continue;
                        }
                    } else if(((vk!=0u && vk==kb.cancel_vk) || scancode==SDL_SCANCODE_X ||
                               scancode==SDL_SCANCODE_BACKSPACE || scancode==SDL_SCANCODE_ESCAPE) &&
                              match.extras.post_match_flow_step()==ClassicPostMatchFlowStep::xp_levelup) {
                        match.extras.reset_post_match_flow_step();
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                        redraw=true;
                        continue;
                    }
                }
                if(scancode==SDL_SCANCODE_ESCAPE) {
                    input.running=false;
                } else if(vk!=0u && vk==kb.pause_vk && !stopped &&
                          !match.extras.frontend_active() &&
                          match.password_ui.mode==ClassicPasswordOverlayMode::hidden) {
                    input.toggle_pause();
                    if(input.paused)match.pause_menu_cursor=0u;
                    match.extras.set_focus_loss_paused(false);
                    clear_classic_sdl_keys(match,input);
                    nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
                    if(!stopped)message.clear();
                } else if(scancode==SDL_SCANCODE_F2) {
                    cycle_classic_sdl_language(match);
                    ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                } else if(scancode==SDL_SCANCODE_F3) {
                    match.debug_overlay=!match.debug_overlay;
                } else if(scancode==SDL_SCANCODE_F6) {
                    if((SDL_GetModState() & KMOD_SHIFT)!=0) {
                        if(!match.foundation.original_rules_locked()) {
                            const fs::path pack_root=match.mod_manager.has_mod() ? match.mod_manager.mod_root() : fs::path{};
                            const auto cyc=cycle_classic_mod_custom_shader(match.foundation,pack_root,match.language);
                            if(cyc.switched) {
                                match.extras.trigger_action_toast(ClassicEventToastKind::shader_switched,cyc.toast_label);
                                ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            }
                        }
                    } else {
                        match.extras.cycle_shader();
                        match.extras.notify_shader_switched(match.language);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    }
                } else if(scancode==SDL_SCANCODE_F8 && (SDL_GetModState() & KMOD_SHIFT)!=0) {
                    if(match.extras.is_rewinding()) {
                        if(auto live=match.extras.stop_instant_replay())match.state=*live;
                        match.extras.notify_instant_replay_toggled(false,match.language);
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else if(match.extras.start_instant_replay(match.state)) {
                        input.paused=false;
                        clear_classic_sdl_keys(match,input);
                        match.extras.notify_instant_replay_toggled(true,match.language);
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    }
                } else if(scancode==SDL_SCANCODE_F8) {
                    match.ct2_cinematic_enabled=!match.ct2_cinematic_enabled;
                    if(!match.ct2_cinematic_enabled) {
                        match.ct2_preview_scene=ClassicCt2SceneKind::none;
                        match.ct2_beat.reset();
                    }
                    match.user_config.ct2_split_view_default=match.ct2_cinematic_enabled;
                    (void)persist_classic_sdl_user_config(match);
                    const std::wstring msg(match.ct2_cinematic_enabled
                        ? classic_ct2_pick(match.language,L"CT2 Split View: ON (F8)",L"\u0639\u0631\u0636 CT2 \u0627\u0644\u0645\u0642\u0633\u0651\u0645: \u0645\u0641\u0639\u0651\u0644 (F8)",L"CT2\u5206\u5272\u8868\u793A: ON (F8)")
                        : classic_ct2_pick(match.language,L"Top-Down Tactical Pitch: ON (F8)",L"\u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u062A\u0643\u062A\u064A\u0643\u064A \u0627\u0644\u0639\u0644\u0648\u064A: \u0645\u0641\u0639\u0651\u0644 (F8)",L"\u4FEF\u77B0\u30BF\u30AF\u30C6\u30A3\u30AB\u30EB\u8868\u793A: ON (F8)"));
                    match.extras.trigger_action_toast(ClassicEventToastKind::shader_switched,msg);
                    ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                } else if(scancode==SDL_SCANCODE_F9 &&
                          ((SDL_GetModState() & KMOD_SHIFT)!=0 || !match.extras.has_save_directory()) &&
                          match.sprite_pack_path) {
                    (void)reload_classic_sdl_sprite_pack(match);
                } else if(scancode==SDL_SCANCODE_F9 && match.extras.has_save_directory()) {
                    const std::wstring qmsg=match.extras.quick_load_slot(0u,match.state,match.identity,match.language);
                    load_classic_sdl_slot_cmsf(match,0u);
                    if(!qmsg.empty()) {
                        match.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,qmsg);
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    } else {
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    }
                    sync_telemetry_on_load(match);
                    match.duel_cutin.sync_choreo_from_state(match.state,match.language);
                } else if(match.extras.settings_card().active()) {
                    auto& scard=match.extras.mutable_settings_card();
                    if(scancode==SDL_SCANCODE_F2) {
                        cycle_classic_sdl_language(match);
                    } else if(scancode==SDL_SCANCODE_TAB || scancode==SDL_SCANCODE_PAGEDOWN || scancode==SDL_SCANCODE_PAGEUP) {
                        match.settings_page=static_cast<std::uint8_t>(1u-match.settings_page);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_ESCAPE ||
                              scancode==SDL_SCANCODE_X || (vk!=0u && vk==kb.cancel_vk)) {
                        scard.close();
                        bool ret_pause=false;
                        (void)match.sp_runtime.nav_back(ret_pause);
                        if(ret_pause)input.paused=true;
                        if(match.extras.frontend_active() &&
                           match.extras.frontend_shell().current_screen()==agy::FrontEndScreen::SettingsMenu) {
                            (void)match.extras.handle_frontend_input(agy::NavInput::Cancel,match.language);
                        }
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else if(match.settings_page==1u) {
                        if(scancode==SDL_SCANCODE_UP || scancode==SDL_SCANCODE_DOWN) {
                            if(scancode==SDL_SCANCODE_UP && match.settings_gfx_cursor==0u) {
                                match.settings_page=0u;
                            } else {
                                match.settings_gfx_cursor=static_cast<std::uint8_t>(
                                    (match.settings_gfx_cursor+(scancode==SDL_SCANCODE_UP ? 3u : 1u))%4u);
                            }
                            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                        } else if(scancode==SDL_SCANCODE_LEFT || scancode==SDL_SCANCODE_RIGHT) {
                            if(handle_classic_sdl_settings_gfx_action(match,scancode==SDL_SCANCODE_LEFT ? -1 : 1)) {
                                ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                            }
                        } else if(scancode==SDL_SCANCODE_DELETE || scancode==SDL_SCANCODE_BACKSPACE) {
                            if(handle_classic_sdl_settings_gfx_action(match,2)) {
                                ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            }
                        } else if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                                  scancode==SDL_SCANCODE_SPACE ||
                                  scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER) {
                            if(handle_classic_sdl_settings_gfx_action(match,0)) {
                                ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            }
                        }
                    } else if(scancode==SDL_SCANCODE_BACKSPACE) {
                        scard.close();
                        bool ret_pause=false;
                        (void)match.sp_runtime.nav_back(ret_pause);
                        if(ret_pause)input.paused=true;
                        if(match.extras.frontend_active() &&
                           match.extras.frontend_shell().current_screen()==agy::FrontEndScreen::SettingsMenu) {
                            (void)match.extras.handle_frontend_input(agy::NavInput::Cancel,match.language);
                        }
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_UP || scancode==SDL_SCANCODE_DOWN) {
                        if(scancode==SDL_SCANCODE_DOWN && scard.cursor()==ClassicSettingsOverlay::kRowCount-1u) {
                            match.settings_page=1u;
                            match.settings_gfx_cursor=0u;
                        } else {
                            scard.move_cursor(scancode==SDL_SCANCODE_UP ? -1 : 1);
                        }
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_LEFT || scancode==SDL_SCANCODE_RIGHT) {
                        if(scard.adjust_or_activate(scancode==SDL_SCANCODE_LEFT ? -1 : 1,
                                                    match.extras,match.audio_mixer,match.language)) {
                            sync_classic_sdl_sp_settings(match,true);
                            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                        }
                    } else if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                              scancode==SDL_SCANCODE_SPACE ||
                              scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER) {
                        const auto row=scard.cursor();
                        if(scard.adjust_or_activate(0,match.extras,match.audio_mixer,match.language)) {
                            sync_classic_sdl_sp_settings(match,true);
                            match.sp_runtime.nav_apply_settings();
                            if(row==7u) {
                                match.host_audio.play_test_chime_chiptune_fallback(match.audio_mixer);
                            } else {
                                ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            }
                        }
                    }
                } else if(match.extras.mod_browser().active()) {
                    auto& mb=match.extras.mutable_mod_browser();
                    if(scancode==SDL_SCANCODE_F2) {
                        cycle_classic_sdl_language(match);
                        mb.scan(match.extras,match.mod_manager.mod_root(),match.language);
                    } else if(scancode==SDL_SCANCODE_ESCAPE || scancode==SDL_SCANCODE_BACKSPACE ||
                              scancode==SDL_SCANCODE_X || (vk!=0u && vk==kb.cancel_vk)) {
                        mb.close();
                        bool ret_pause=false;
                        (void)match.sp_runtime.nav_back(ret_pause);
                        if(match.extras.frontend_active() &&
                           match.extras.frontend_shell().current_screen()==agy::FrontEndScreen::ModManagerMenu) {
                            (void)match.extras.handle_frontend_input(agy::NavInput::Cancel,match.language);
                        }
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_UP || scancode==SDL_SCANCODE_DOWN) {
                        mb.move_cursor(scancode==SDL_SCANCODE_UP ? -1 : 1);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                              scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER) {
                        if(const auto* sel=mb.selected_entry()) {
                            try {
                                match.mod_manager.load_mod_pack(
                                    sel->pack_dir,match.story,match.audio_mixer,match.extras,match.sprite_renderer);
                                attach_classic_mod_sprite_companion(
                                    sel->pack_dir,match.sprite_renderer,match.sprite_pack_path,true);
                                if(match.foundation.is_initialized()) {
                                    std::string hr_err;
                                    (void)attach_classic_mod_pack_with_showcase_glsl(
                                        match.foundation,sel->pack_dir,hr_err);
                                    const bool rebirth_fx=match.extras.difficulty().id!=agy::DifficultyProfileId::original;
                                    sync_classic_lighting_schedule_from_state(match.foundation,match.state,rebirth_fx);
                                }
                                match.sp_runtime.set_active_mod_pack(sel->pack_id,sel->pack_dir);
                                match.sp_runtime.nav_apply_mods();
                                mb.set_status_message(
                                    std::wstring(classic_ct2_pick(match.language,L"Activated: ",L"\u062A\u0645 \u062A\u0641\u0639\u064A\u0644: ",L"\u6709\u52B9\u5316: "))+
                                    match.mod_manager.active_mod_title(match.language));
                                if(match.mod_manager.has_scripts()) {
                                    (void)fire_classic_mod_hook(match,agy::ScriptHook::on_kickoff,
                                        classic_period_number(match.state,match.flow));
                                }
                                ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            } catch(const std::exception& err) {
                                const std::string msg=err.what();
                                mb.set_status_message(std::wstring(msg.begin(),msg.end()));
                                ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                            }
                        }
                    } else if(scancode==SDL_SCANCODE_DELETE || scancode==SDL_SCANCODE_C) {
                        match.mod_manager=ClassicHostModManager{};
                        match.story=ClassicHostStoryController{};
                        if(match.foundation.is_initialized())match.foundation.hot_reload_watcher().detach();
                        (void)match.extras.set_shader_by_name("crisp_pixel");
                        match.mod_hook_banner.reset();
                        match.mod_banner_ticks=0u;
                        match.sp_runtime.set_active_mod_pack("",fs::path{});
                        match.sp_runtime.nav_apply_mods();
                        mb.set_status_message(std::wstring(classic_ct2_pick(
                            match.language,
                            L"Cleared mod pack (Classic defaults)",
                            L"\u062A\u0645 \u0625\u0644\u063A\u0627\u0621 \u0627\u0644\u0625\u0636\u0627\u0641\u0629 (\u0627\u0644\u0648\u0636\u0639 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A)",
                            L"MOD\u3092\u89E3\u9664\u3057\u307E\u3057\u305F")));
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    }
                } else if(match.extras.frontend_active()) {
                    const auto& shell=match.extras.frontend_shell();
                    if(match.codex_open) {
                        if(scancode==SDL_SCANCODE_LEFTBRACKET || scancode==SDL_SCANCODE_LEFT) {
                            match.extras.cycle_selected_campaign_stage(-1);
                            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                        } else if(scancode==SDL_SCANCODE_RIGHTBRACKET || scancode==SDL_SCANCODE_RIGHT) {
                            match.extras.cycle_selected_campaign_stage(1);
                            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                        } else if(scancode==SDL_SCANCODE_D) {
                            match.extras.cycle_difficulty(1);
                            match.sp_runtime.set_difficulty(match.extras.difficulty().id);
                            match.extras.notify_difficulty_cycled(match.language);
                            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                        } else if(scancode==SDL_SCANCODE_TAB || scancode==SDL_SCANCODE_ESCAPE ||
                                  scancode==SDL_SCANCODE_X || (vk!=0u && vk==kb.cancel_vk)) {
                            match.codex_open=false;
                            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                        }
                    } else if(scancode==SDL_SCANCODE_TAB &&
                              (shell.current_screen()==agy::FrontEndScreen::TitleScreen ||
                               shell.current_screen()==agy::FrontEndScreen::CampaignMenu)) {
                        match.codex_open=true;
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    } else {
                    const bool stage_row=(shell.current_screen()==agy::FrontEndScreen::TitleScreen ||
                        (shell.current_screen()==agy::FrontEndScreen::CampaignMenu && shell.focused_index()==0u));
                    if(scancode==SDL_SCANCODE_LEFTBRACKET || (stage_row && scancode==SDL_SCANCODE_LEFT)) {
                        match.extras.cycle_selected_campaign_stage(-1);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_RIGHTBRACKET || (stage_row && scancode==SDL_SCANCODE_RIGHT)) {
                        match.extras.cycle_selected_campaign_stage(1);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_D) {
                        match.extras.cycle_difficulty(1);
                        match.sp_runtime.set_difficulty(match.extras.difficulty().id);
                        match.extras.notify_difficulty_cycled(match.language);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else {
                        std::optional<agy::NavInput> nav;
                        if(scancode==SDL_SCANCODE_UP)nav=agy::NavInput::Up;
                        else if(scancode==SDL_SCANCODE_DOWN)nav=agy::NavInput::Down;
                        else if(scancode==SDL_SCANCODE_LEFT)nav=agy::NavInput::Left;
                        else if(scancode==SDL_SCANCODE_RIGHT)nav=agy::NavInput::Right;
                        else if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                                scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER)nav=agy::NavInput::Confirm;
                        else if((vk!=0u && vk==kb.cancel_vk) || scancode==SDL_SCANCODE_X)nav=agy::NavInput::Cancel;
                        if(nav) {
                            const auto prev_screen=match.extras.frontend_shell().current_screen();
                            const auto act=match.extras.handle_frontend_input(*nav,match.language);
                            const auto next_screen=match.extras.frontend_shell().current_screen();
                            if(*nav==agy::NavInput::Confirm)ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            else if(*nav==agy::NavInput::Cancel)ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                            else ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                            if(act.kind==agy::ShellActionKind::ExitApplication)input.running=false;
                            else if(act.kind==agy::ShellActionKind::OpenPasswordEntry && match.password_content) {
                                match.extras.close_frontend_shell();
                                open_classic_password_entry(match);
                            } else if(act.kind==agy::ShellActionKind::StartNewCampaign ||
                                      act.kind==agy::ShellActionKind::LaunchExhibitionMatch) {
                                if(apply_classic_frontend_stage_selection(
                                        match.extras.selected_campaign_stage(),match.content,match.state)) {
                                    match.stats=ClassicMatchStats{};
                                    match.seen_story_cutscene=0;
                                    sync_telemetry_on_load(match);
                                    match.extras.push_highlight_frame(match.state, options.render ? 1700000000ULL : 0u);
                                    match.live_frame_index=0u;
                                    match.sp_runtime.on_match_started(match.state,match.language);
                                    match.sp_runtime.nav_sync_match_play();
                                    if(act.kind==agy::ShellActionKind::StartNewCampaign) {
                                        match.extras.mutable_campaign_loop().open_pre_match_intro(
                                            match.extras.selected_campaign_stage(),
                                            match.extras.difficulty().id,
                                            match.extras.save_directory());
                                    }
                                }
                            } else if(act.kind==agy::ShellActionKind::ContinueCampaignSlot &&
                                      match.extras.has_save_directory()) {
                                const std::wstring qmsg=match.extras.quick_load_slot(
                                    act.payload_index,match.state,match.identity,match.language);
                                load_classic_sdl_slot_cmsf(match,static_cast<std::size_t>(act.payload_index));
                                sync_telemetry_on_load(match);
                                match.duel_cutin.sync_choreo_from_state(match.state,match.language);
                                if(!qmsg.empty()) {
                                    match.extras.trigger_action_toast(ClassicEventToastKind::quick_saved,qmsg);
                                    ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                                } else {
                                    ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                                }
                            } else if(act.kind==agy::ShellActionKind::ToggleModPack ||
                                      (prev_screen!=agy::FrontEndScreen::ModManagerMenu &&
                                       next_screen==agy::FrontEndScreen::ModManagerMenu)) {
                                match.sp_runtime.nav_enter_mods(false);
                                match.extras.mutable_mod_browser().open(
                                    match.extras,match.mod_manager.mod_root(),match.language);
                            } else if(prev_screen!=agy::FrontEndScreen::SettingsMenu &&
                                      next_screen==agy::FrontEndScreen::SettingsMenu) {
                                match.sp_runtime.nav_enter_settings(false);
                                match.settings_page=0u;match.settings_gfx_cursor=0u;match.extras.mutable_settings_card().open();
                            }
                        }
                    }
                    }
                } else if(scancode==SDL_SCANCODE_F4 && (event.key.keysym.mod & KMOD_SHIFT)!=0) {
                    match.sp_runtime.toggle_achievements_gallery();
                    if(match.sp_runtime.achievements_gallery_active())ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    else ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                } else if(scancode==SDL_SCANCODE_F4) {
                    (void)dispatch_classic_story_input(
                        match.story,match.extras,match.audio_mixer,&match.host_audio,
                        ClassicStoryActionInput::toggle_auto,match.language);
                } else if(scancode==SDL_SCANCODE_F7) {
                    if(match.story.active()) {
                        (void)dispatch_classic_story_input(
                            match.story,match.extras,match.audio_mixer,&match.host_audio,
                            ClassicStoryActionInput::skip_all,match.language);
                    } else if((event.key.keysym.mod & KMOD_SHIFT)!=0) {
                        match.story.preview_entry_scene();
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    } else {
                        match.ct2_cinematic_enabled=!match.ct2_cinematic_enabled;
                        if(!match.ct2_cinematic_enabled)match.ct2_preview_scene=ClassicCt2SceneKind::none;
                    }
                } else if(match.extras.preview_story_cutscene()) {
                    if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                       scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER) {
                        (void)match.extras.advance_story_cutscene_page(match.story,match.flow);
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    } else if((vk!=0u && vk==kb.cancel_vk) || scancode==SDL_SCANCODE_X ||
                              scancode==SDL_SCANCODE_ESCAPE) {
                        match.extras.close_story_cutscene();
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    }
                } else if(match.story.active()) {
                    if((vk!=0u && vk==kb.speed_tab_vk) || scancode==SDL_SCANCODE_TAB) {
                        (void)handle_classic_sdl_story_action(
                            match,ClassicStoryActionInput::cycle_speed,&input,options.render.has_value());
                    } else if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                              scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER) {
                        (void)handle_classic_sdl_story_action(
                            match,ClassicStoryActionInput::confirm,&input,options.render.has_value());
                    } else if((vk!=0u && vk==kb.cancel_vk) || scancode==SDL_SCANCODE_X) {
                        (void)handle_classic_sdl_story_action(
                            match,ClassicStoryActionInput::skip_scene,&input,options.render.has_value());
                    } else if(scancode==SDL_SCANCODE_UP || scancode==SDL_SCANCODE_LEFT) {
                        (void)handle_classic_sdl_story_action(
                            match,ClassicStoryActionInput::choice_prev,&input,options.render.has_value());
                    } else if(scancode==SDL_SCANCODE_DOWN || scancode==SDL_SCANCODE_RIGHT) {
                        (void)handle_classic_sdl_story_action(
                            match,ClassicStoryActionInput::choice_next,&input,options.render.has_value());
                    }
                } else if(((vk!=0u && vk==kb.tactics_vk) || scancode==SDL_SCANCODE_BACKSPACE) &&
                          match.flow.stage==ClassicMatchFlowStage::interval &&
                          match.password_ui.mode==ClassicPasswordOverlayMode::hidden) {
                    if((vk!=0u && vk==kb.tactics_vk) || !match.tactics_overlay) {
                        match.tactics_overlay=!match.tactics_overlay;
                        if(match.tactics_overlay)sync_tactics_ui_from_session(match);
                    } else {
                        const auto mask=sdl_pad_mask_for_event(event.key.keysym,&kb);
                        if(mask)handle_classic_tactics_input(match,mask);
                    }
                } else if(vk!=0u && vk==kb.password_vk && match.password_content) {
                    if(match.password_ui.mode==ClassicPasswordOverlayMode::hidden) {
                        if(!open_classic_password_display(match,std::array<std::uint8_t,2>{0u,0u}))
                            open_classic_password_entry(match);
                    } else if(match.password_ui.mode==ClassicPasswordOverlayMode::display) {
                        open_classic_password_entry(match);
                    } else {
                        match.password_ui.mode=ClassicPasswordOverlayMode::hidden;
                    }
                } else if(match.password_ui.mode==ClassicPasswordOverlayMode::entry) {
                    if(scancode==SDL_SCANCODE_ESCAPE) {
                        match.password_ui.mode=ClassicPasswordOverlayMode::hidden;
                        ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_LEFT || scancode==SDL_SCANCODE_RIGHT) {
                        classic_step_password_symbols_gamepad(
                            match.password_ui.keyboard.symbols,match.password_ui.keyboard.caret,
                            scancode==SDL_SCANCODE_LEFT?-1:1,0);
                        match.password_ui.entry_touched=true;
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_UP || scancode==SDL_SCANCODE_DOWN) {
                        classic_step_password_symbols_gamepad(
                            match.password_ui.keyboard.symbols,match.password_ui.keyboard.caret,
                            0,scancode==SDL_SCANCODE_UP?1:-1);
                        match.password_ui.entry_touched=true;
                        match.password_ui.last_apply_accepted.reset();
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_BACKSPACE) {
                        classic_backspace_password_symbols(
                            match.password_ui.keyboard.symbols,match.password_ui.keyboard.caret);
                        match.password_ui.entry_touched=true;
                        match.password_ui.last_apply_accepted.reset();
                        match.password_ui.status_text.clear();
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER) {
                        match.password_ui.entry_touched=true;
                        if(submit_classic_password_symbols(match,match.password_ui.keyboard.symbols))
                            ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                        else
                            ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                    } else {
                        const auto mask=sdl_pad_mask_for_event(event.key.keysym,&kb);
                        if(mask)handle_classic_password_input(match,static_cast<std::uint8_t>(mask & 15u),mask);
                    }
                } else if(tactics_active(match)) {
                    if(scancode==SDL_SCANCODE_TAB)step_classic_sdl_tactics_tab(match,1,true);
                    else if(scancode==SDL_SCANCODE_Q)step_classic_sdl_tactics_tab(match,-1,false);
                    else if(scancode==SDL_SCANCODE_E)step_classic_sdl_tactics_tab(match,1,false);
                    else {
                        const auto mask=sdl_pad_mask_for_event(event.key.keysym,&kb);
                        if(mask)handle_classic_tactics_input(match,mask);
                    }
                } else if(input.paused && !stopped && !replay && !match.extras.preview_story_cutscene() &&
                          match.password_ui.mode==ClassicPasswordOverlayMode::hidden) {
                    const bool focus_only=match.extras.focus_loss_paused();
                    if(focus_only) {
                        match.pause_menu_cursor=0u;
                    }
                    if(scancode==SDL_SCANCODE_UP && !focus_only) {
                        match.pause_menu_cursor=static_cast<std::uint8_t>((match.pause_menu_cursor+4u)%6u);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_DOWN && !focus_only) {
                        match.pause_menu_cursor=static_cast<std::uint8_t>((match.pause_menu_cursor+2u)%6u);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if((scancode==SDL_SCANCODE_LEFT || scancode==SDL_SCANCODE_RIGHT) && !focus_only) {
                        match.pause_menu_cursor=static_cast<std::uint8_t>(match.pause_menu_cursor^1u);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if(scancode==SDL_SCANCODE_TAB && !focus_only) {
                        match.pause_menu_cursor=static_cast<std::uint8_t>((match.pause_menu_cursor+1u)%6u);
                        ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                    } else if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                              scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER) {
                        switch(focus_only ? ClassicPauseMenuActionId::resume
                                          : static_cast<ClassicPauseMenuActionId>(match.pause_menu_cursor)) {
                        case ClassicPauseMenuActionId::resume:
                            input.paused=false;
                            match.extras.set_focus_loss_paused(false);
                            clear_classic_sdl_keys(match,input);
                            nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
                            message.clear();
                            break;
                        case ClassicPauseMenuActionId::tactics_subs:
                            match.tactics_overlay=true;
                            sync_tactics_ui_from_session(match);
                            input.paused=false;
                            match.extras.set_focus_loss_paused(false);
                            clear_classic_sdl_keys(match,input);
                            nmi_timing.reset(ClassicNmiFrameAccumulator::Clock::now());
                            message.clear();
                            break;
                        case ClassicPauseMenuActionId::save_load:
                            match.extras.mutable_keybind_help().close();
                            match.extras.mutable_stats_drawer().close();
                            match.extras.mutable_settings_card().close();
                            match.extras.mutable_save_browser().open(match.extras,match.identity,match.language);
                            break;
                        case ClassicPauseMenuActionId::settings_audio:
                            match.extras.mutable_save_browser().close();
                            match.extras.mutable_keybind_help().close();
                            match.extras.mutable_stats_drawer().close();
                            match.sp_runtime.nav_enter_settings(true);
                            match.settings_page=0u;match.settings_gfx_cursor=0u;match.extras.mutable_settings_card().open();
                            break;
                        case ClassicPauseMenuActionId::controls_help:
                            match.extras.mutable_save_browser().close();
                            match.extras.mutable_stats_drawer().close();
                            match.extras.mutable_settings_card().close();
                            match.extras.mutable_keybind_help().open();
                            break;
                        case ClassicPauseMenuActionId::return_title:
                            match.extras.return_to_frontend_title(
                                input.paused,match.preview_pause_menu,match.language);
                            clear_classic_sdl_keys(match,input);
                            break;
                        }
                        ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                    }
                    redraw=true;
                    continue;
                } else if(!input.paused) {
                    bool cutin_consumed=false;
                    if(!replay && match.duel_cutin.active() && !event.key.repeat &&
                       !match.extras.save_browser().active() && !match.extras.keybind_help().active() &&
                       !match.extras.stats_drawer().active() && !match.extras.settings_card().active() &&
                       !match.extras.mod_browser().active() && !match.extras.frontend_active() &&
                       !match.extras.campaign_loop().intro_active() && !match.extras.replay_theater().active()) {
                        if((vk!=0u && vk==kb.speed_tab_vk) || scancode==SDL_SCANCODE_TAB) {
                            match.duel_cutin.cycle_speed_mode();
                            cutin_consumed=true;
                        } else if((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                                  scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER) {
                            (void)match.duel_cutin.skip_beat(
                                &match.audio_mixer,&match.host_audio,&match.foundation,match.extras.render_check_active());
                            if(!classic_duel_cutin_has_interactive_menu(match.state.session))cutin_consumed=true;
                        } else if((vk!=0u && vk==kb.cancel_vk) || scancode==SDL_SCANCODE_X) {
                            (void)match.duel_cutin.skip_all();
                            if(!classic_duel_cutin_has_interactive_menu(match.state.session))cutin_consumed=true;
                        }
                    }
                    if(!cutin_consumed && !replay && match.ct2_beat.active && !event.key.repeat &&
                       match.password_ui.mode==ClassicPasswordOverlayMode::hidden &&
                       ((vk!=0u && vk==kb.confirm_vk) || scancode==SDL_SCANCODE_Z ||
                        scancode==SDL_SCANCODE_RETURN || scancode==SDL_SCANCODE_KP_ENTER ||
                        (vk!=0u && vk==kb.cancel_vk) || scancode==SDL_SCANCODE_X)) {
                        match.ct2_beat.skip_requested=true;
                        redraw=true;
                        cutin_consumed=true;
                    }
                    if(!cutin_consumed) {
                        const bool is_sp_hotkey_safe=
                            match.password_ui.mode==ClassicPasswordOverlayMode::hidden &&
                            (vk==0u || (vk!=kb.confirm_vk && vk!=kb.cancel_vk && vk!=kb.tactics_vk &&
                                        vk!=kb.password_vk && vk!=kb.pause_vk && vk!=kb.speed_tab_vk));
                        if(is_sp_hotkey_safe && scancode==SDL_SCANCODE_L) {
                            match.sp_runtime.toggle_level_panel();
                            ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                        } else if(is_sp_hotkey_safe && scancode==SDL_SCANCODE_K) {
                            if((event.key.keysym.mod & KMOD_SHIFT)!=0) {
                                if(match.sp_runtime.skip_current_tutorial_lesson())
                                    ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            } else {
                                match.sp_runtime.toggle_tutorial();
                                if(match.sp_runtime.tutorial_enabled())ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                                else ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                            }
                        } else if(is_sp_hotkey_safe && scancode==SDL_SCANCODE_U) {
                            match.sp_runtime.toggle_achievements_gallery();
                            if(match.sp_runtime.achievements_gallery_active())ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            else ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                        } else if(is_sp_hotkey_safe && scancode==SDL_SCANCODE_H) {
                            std::uint32_t target_frame=0u;
                            if(match.extras.open_replay_theater(match.state,match.language)) {
                                if(match.sp_runtime.trigger_or_cycle_highlights(
                                       match.extras.replay_theater().total_frames(),match.language,target_frame)) {
                                    (void)match.extras.mutable_replay_theater().seek_frame(target_frame);
                                }
                                clear_classic_sdl_keys(match,input);
                                sync_classic_sdl_choreo_replay_theater(match);
                                ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                            }
                        } else {
                            classic_sdl_key_update(match,vk,true);
                        }
                    }
                }
            }
            if(event.type==SDL_KEYDOWN && !event.key.repeat && event.key.keysym.scancode==SDL_SCANCODE_F5 && !recording && match.extras.has_save_directory()) {
                (void)match.extras.quick_save_slot(0u,match.state,match.identity,match.campaign_continue.campaign,match.language);
                save_classic_sdl_slot_cmsf(match,0u);
                match.extras.notify_quick_saved(0u,match.language);
                ClassicAudioEventRouter::play_menu_cursor(match.audio_mixer,&match.host_audio);
                redraw=true;
            }
            if(event.type==SDL_KEYDOWN && !event.key.repeat && event.key.keysym.scancode==SDL_SCANCODE_F5 && recording) {
                input.paused=true;
                input.clear();
                const auto file="checkpoint-"+std::to_string(match.state.last_sequence)+".cmjmatch";
                try {
                    recording->save(file,match.state);
                    if(match.story.story_flow().current_stage()!=0u) {
                        (void)match.story.save_story_flow_snapshot_file(classic_sdl_cmsf_sidecar(file));
                    }
                    message="Saved "+file+(stopped?". Match stopped.":". Press Space to continue.");
                    ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                } catch(const std::exception& e) {
                    message=e.what();
                    ClassicAudioEventRouter::play_menu_cancel(match.audio_mixer,&match.host_audio);
                }
            }
            redraw=true;
        }
        if(!input.running)break;
        if(!replay && !stopped && input.active() && classic_sdl_overlay_nav_active(match,input)) {
            const auto gp_pressed=match.extras.gamepad_nav().update(
                static_cast<std::uint16_t>(sdl_btn_nav | sdl_stick_nav),SDL_GetTicks64());
            if(gp_pressed!=0u) {
                dispatch_classic_sdl_gamepad_nav(
                    match,input,redraw,nmi_timing,stopped,message,options.render.has_value(),gp_pressed);
            }
        } else {
            match.extras.gamepad_nav().reset();
        }
        const auto paced=nmi_timing.advance(ClassicNmiFrameAccumulator::Clock::now());
        if(match.online_runtime && match.online_runtime->active() && paced.logic_steps>0u) {
            match.online_runtime->pump(match.kb_combined_held,0u);
            redraw=true;
        }
        const bool rebirth_fx=match.extras.difficulty().id!=agy::DifficultyProfileId::original;
        match.foundation.set_original_rules_locked(!rebirth_fx);
        match.foundation.begin_frame();
        if(match.foundation.poll_supervisory()>0u) {
            clamp_classic_foundation_fx_transforms_to_pitch(match.foundation,match.state,rebirth_fx);
            redraw=true;
        }
        {
            const auto hr=match.foundation.poll_hot_reload_steady(false);
            if(hr.ok && hr.reloaded) {
                if(match.sprite_pack_path) {
                    (void)reload_classic_sdl_sprite_pack(match);
                }
                redraw=true;
            }
        }
        if(!replay && paced.nmi_frames>0u && rebirth_fx &&
           classic_foundation_has_active_fx(match.foundation)) {
            match.foundation.ecs().step_presentation(static_cast<float>(paced.nmi_frames)/60.0f);
            redraw=true;
        }
        if(match.extras.goal_fx().active() && (paced.nmi_frames>0u || paced.logic_steps>0u)) {
            const unsigned dec=std::max(1u,paced.nmi_frames);
            for(unsigned f=0;f<dec;++f)match.extras.goal_fx().tick();
            redraw=true;
        }
        if(match.mod_banner_ticks>0u && (paced.logic_steps>0u || paced.nmi_frames>0u)) {
            const unsigned dec=std::max(1u,paced.nmi_frames);
            match.mod_banner_ticks=dec>=match.mod_banner_ticks ? 0u : (match.mod_banner_ticks-dec);
            if(match.mod_banner_ticks==0u)match.mod_hook_banner.reset();
            redraw=true;
        }
        if(!replay && !input.paused && match.duel_cutin.active() && paced.nmi_frames>0u) {
            for(unsigned f=0;f<paced.nmi_frames;++f) {
                if(match.duel_cutin.tick(
                    &match.audio_mixer,&match.host_audio,&match.foundation,match.extras.render_check_active()))redraw=true;
            }
        }
        const auto fx_before=match.story.current_screen_fx();
        const bool had_fx=fx_before.flash_active() || fx_before.shake_active();
        if(replay && replay->playing() && paced.logic_steps>0u) {
            replay->advance(paced.logic_steps);
            sync_classic_match_flow(match.view_state(),match.flow);
            sync_classic_sdl_audio(match,match.view_state(),replay->pass_outcome());
            redraw=true;
        } else if(!replay && !input.paused && match.extras.is_rewinding() && paced.logic_steps>0u) {
            for(unsigned step=0;step<paced.logic_steps;++step) {
                bool fin=false;
                if(const auto* rstate=match.extras.step_instant_replay(fin)) {
                    match.state=*rstate;
                    if(fin) {
                        if(auto live=match.extras.stop_instant_replay())match.state=*live;
                        break;
                    }
                }
            }
            redraw=true;
        } else if(!replay && !input.paused && match.story.active() && paced.nmi_frames>0u) {
            const auto prev_len=match.story.current_box_view(match.language).body_with_indicator.size();
            for(unsigned f=0;f<paced.nmi_frames && match.story.active();++f) {
                match.story.tick(&match.audio_mixer);
            }
            if(match.story.active() && match.story.current_box_view(match.language).body_with_indicator.size()>prev_len) {
                match.host_audio.notify_story_voice_dub(match.audio_mixer,false);
            }
            (void)input.take(match.state);
            redraw=true;
        } else if(!replay && match.extras.replay_theater().active() && paced.nmi_frames>0u) {
            if(match.extras.replay_theater().is_playing()) {
                for(unsigned f=0;f<paced.nmi_frames;++f) {
                    match.extras.mutable_replay_theater().advance_tick();
                }
                sync_classic_sdl_choreo_replay_theater(match);
            }
            (void)input.take(match.state);
            redraw=true;
        } else if(!replay && !input.paused &&
                  (match.extras.save_browser().active() || match.extras.keybind_help().active() ||
                   match.extras.stats_drawer().active() || match.extras.settings_card().active() ||
                   match.extras.mod_browser().active())) {
            (void)input.take(match.state);
        } else if(!replay && !input.paused && (paced.logic_steps>0u || (had_fx && paced.nmi_frames>0u))) {
            if(had_fx && paced.nmi_frames>0u) {
                for(unsigned f=0;f<paced.nmi_frames;++f) {
                    match.story.tick(&match.audio_mixer);
                }
                redraw=true;
            }
            for(unsigned step=0;step<paced.logic_steps && !stopped;++step) {
                if(match.story.active() || match.extras.frontend_active() || match.extras.save_browser().active() ||
                   match.extras.replay_theater().active() || match.extras.keybind_help().active() ||
                   match.extras.stats_drawer().active() || match.extras.settings_card().active() ||
                   match.extras.mod_browser().active() || match.extras.campaign_loop().intro_active()) {
                    (void)input.take(match.state);
                    redraw=true;
                } else if(tactics_active(match) || match.password_ui.mode!=ClassicPasswordOverlayMode::hidden) {
                    (void)input.take(match.state);
                    redraw=true;
                } else {
                    ClientButtonSample keys{};
                    bool attempted=false;
                    std::string detail;
                    try {
                        if(const auto selected=take_live_input(match,input)) {
                            keys=selected->keys;
                            attempted=true;
                            std::unique_ptr<MatchRuntimeState> pre_goal_state;
                            if(match.extras.audio_settings().auto_replay_on_goal) {
                                pre_goal_state=std::make_unique<MatchRuntimeState>(match.state);
                            }
                            std::unique_ptr<MatchRuntimeState> sp_prev_state;
                            if(!options.render) {
                                sp_prev_state=std::make_unique<MatchRuntimeState>(match.state);
                            }
                            const ClassicMatchStats sp_prev_stats=match.stats;
                            const ClassicMatchFlowState sp_prev_flow=match.flow;
                            const ClassicBenchState sp_prev_bench=match.bench;
                            const auto prev_phase=match.state.session.phase;
                            const std::uint8_t prev_hg=match.state.session.score ? match.state.session.score->left_goals : 0u;
                            const std::uint8_t prev_ag=match.state.session.score ? match.state.session.score->right_goals : 0u;
                            auto result=apply_live_step(match,selected->action);
                            if(result.unsupported) {
                                message=std::string("Play stopped: ")+capability_name(*result.unsupported);
                                detail=std::move(result.diagnostic);
                            } else {
                                ++match.live_frame_index;
                                match.extras.goal_fx().observe(
                                    prev_phase,match.state.session.phase,
                                    prev_hg,prev_ag,
                                    match.state.session.score ? match.state.session.score->left_goals : 0u,
                                    match.state.session.score ? match.state.session.score->right_goals : 0u);
                                match.extras.observe_goal_log_transition(
                                    prev_phase,prev_hg,prev_ag,match.state);
                                match.extras.push_highlight_frame(match.state, options.render ? 1700000000ULL : 0u);
                                if(sp_prev_state) {
                                    bool tut_step=false;
                                    bool ach_unlocked=false;
                                    match.sp_runtime.observe_live_tick(
                                        *sp_prev_state,match.state,sp_prev_stats,match.stats,
                                        sp_prev_flow,match.flow,sp_prev_bench,match.bench,
                                        match.language,match.live_frame_index,tut_step,ach_unlocked);
                                    match.sp_runtime.sync_weather_cycle(
                                        match.state,
                                        match.language,
                                        match.foundation.is_initialized() ? &match.foundation.ecs() : nullptr,
                                        rebirth_fx || match.mod_manager.has_mod(),
                                        match.extras.render_check_active() || match.weather_preview_active);
                                    if((match.flow.stage==ClassicMatchFlowStage::finished &&
                                        sp_prev_flow.stage!=ClassicMatchFlowStage::finished) ||
                                       (match.state.session.phase==FieldSessionPhase::match_result_pending &&
                                        prev_phase!=FieldSessionPhase::match_result_pending)) {
                                        bool post_ach=false;
                                        match.sp_runtime.observe_post_match(
                                            match.state,match.flow,match.stats,&match.bench,match.language,post_ach);
                                    }
                                }
                                sync_classic_sdl_audio(match,match.state,result.pass_outcome);
                                match.story.observe_match_state(match.state.session,match.stats,&match.audio_mixer);
                                match.extras.mutable_campaign_loop().observe_match_state(
                                    match.state,match.flow,match.content,match.password_content,
                                    match.extras.difficulty().id,match.extras.save_directory());
                                if(pre_goal_state &&
                                   match.extras.observe_goal_for_auto_replay(*pre_goal_state,match.state,match.language)) {
                                    clear_classic_sdl_keys(match,input);
                                    ClassicAudioEventRouter::play_menu_confirm(match.audio_mixer,&match.host_audio);
                                    break;
                                }
                            }
                        }
                    } catch(const std::exception& e) {message=std::string("Play stopped: ")+e.what();}
                    if(!message.empty()) {
                        stopped=input.paused=true;
                        input.clear();
                        std::cerr<<message<<" at sequence "<<match.state.last_sequence<<'\n';
                        if(recording)recording->stopped(keys,match.state,detail.empty() ? message : message+'\n'+detail);
                    } else if(attempted && recording)recording->accepted(keys,match.state);
                    redraw=true;
                }
            }
        }
        if(match.extras.event_toast_active() && paced.nmi_frames>0u) {
            for(unsigned f=0;f<paced.nmi_frames;++f)match.extras.tick_event_toast();
            if(!match.extras.event_toast_active())redraw=true;
        }
        if(paced.nmi_frames>0u) {
            for(unsigned f=0;f<paced.nmi_frames;++f)match.sp_runtime.tick_toasts();
            if(!replay && !recording && !input.paused && match.ct2_cinematic_enabled) {
                match.sprite_anim_tick+=paced.nmi_frames;
            }
            if(!replay && !input.paused && !stopped &&
               match.ct2_cinematic_enabled && !options.record &&
               is_placeholder_presentation_pending(match.state.session)) {
                const ClassicCt2SceneKind cur_scene=resolve_classic_ct2_scene(
                    match.state,match.ct2_preview_scene,match.ct2_cinematic_enabled,match.story.active());
                if(!match.ct2_beat.active ||
                   match.ct2_beat.phase!=match.state.session.phase ||
                   match.ct2_beat.sequence!=match.state.last_sequence) {
                    match.ct2_beat.active=true;
                    match.ct2_beat.phase=match.state.session.phase;
                    match.ct2_beat.sequence=match.state.last_sequence;
                    match.ct2_beat.frames_elapsed=0u;
                    match.ct2_beat.target_frames=classic_ct2_beat_duration_frames(cur_scene);
                    match.ct2_beat.skip_requested=false;
                } else {
                    match.ct2_beat.frames_elapsed=static_cast<std::uint8_t>(std::min<unsigned>(
                        255u,static_cast<unsigned>(match.ct2_beat.frames_elapsed)+paced.nmi_frames));
                }
            } else if(!is_placeholder_presentation_pending(match.state.session)) {
                match.ct2_beat.reset();
            }
            redraw=true;
        }
        {
            const auto audio_start=Clock::now();
            if(!replay && !match.no_audio) {
                sync_classic_sdl_audio(match,match.view_state(),std::nullopt);
            }
            if(audio_device!=0 && !match.audio_mixer.is_headless_silent() && !match.audio_mixer.is_muted()) {
                const Uint32 target_bytes=4096u*2u*sizeof(std::int16_t);
                const Uint32 queued=SDL_GetQueuedAudioSize(audio_device);
                if(queued<target_bytes) {
                    const std::size_t need_frames=std::min<std::size_t>(2048u,(target_bytes-queued)/(2u*sizeof(std::int16_t)));
                    if(need_frames>=256u) {
                        audio_pcm.resize(need_frames*2u);
                        match.host_audio.render_frames(match.audio_mixer,audio_pcm.data(),need_frames);
                        SDL_QueueAudio(audio_device,audio_pcm.data(),static_cast<Uint32>(audio_pcm.size()*sizeof(std::int16_t)));
                    }
                }
            }
            const auto audio_us=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-audio_start).count();
            if(audio_us>0)match.foundation.record_audio_us(static_cast<std::uint64_t>(audio_us));
        }
        if(redraw) {
            const auto render_start=Clock::now();
            present(renderer.get(),match.display_width,match,input.paused,message,recording.has_value(),ui_cache,&gl_ctx);
            const auto render_us=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-render_start).count();
            if(render_us>0)match.foundation.record_render_us(static_cast<std::uint64_t>(render_us));
            redraw=false;
            if(options.capture_live_bmp) {
                int out_w=match.display_width,out_h=height;
                (void)SDL_GetRendererOutputSize(renderer.get(),&out_w,&out_h);
                SdlPtr<SDL_Surface,SDL_FreeSurface> cap(
                    SDL_CreateRGBSurfaceWithFormat(0,out_w,out_h,32,SDL_PIXELFORMAT_ARGB8888),SDL_FreeSurface);
                if(cap && SDL_RenderReadPixels(renderer.get(),nullptr,SDL_PIXELFORMAT_ARGB8888,cap->pixels,cap->pitch)==0) {
                    if(!options.capture_live_bmp->parent_path().empty()) {
                        std::error_code ec;
                        fs::create_directories(options.capture_live_bmp->parent_path(),ec);
                    }
                    if(SDL_SaveBMP(cap.get(),options.capture_live_bmp->u8string().c_str())!=0) {
                        throw std::runtime_error(SDL_GetError());
                    }
                } else {
                    throw std::runtime_error(SDL_GetError());
                }
                input.running=false;
            }
        }
        const auto frame_now=Clock::now();
        const auto frame_dt_us=std::chrono::duration_cast<std::chrono::microseconds>(frame_now-last_frame_ts).count();
        last_frame_ts=frame_now;
        const double measured_fps=frame_dt_us>0
            ? std::clamp(1000000.0/static_cast<double>(frame_dt_us),1.0,240.0)
            : 60.0;
        match.foundation.end_frame(measured_fps);
        SDL_Delay(2);
    }
    if(gl_ctx.active()) {
        (void)gl_ctx.make_current();
        match.foundation.shutdown();
    }
    gl_ctx.reset();
    ui_cache.reset();
    if(match.online_runtime) {
        match.online_runtime->stop();
    }
    if(recording)recording->save("end.cmjmatch",match.state);
    if(!replay && !options.render && match.extras.has_save_directory()) {
        (void)match.sp_runtime.sync_runtime_to_user_config(true);
    }
    return 0;
}
std::string build_sdl_all_self_checks_json(
    const ClassicModPackSelfCheckManifestInfo& minfo,
    const ClassicSpritePackRenderer* spr,
    const ClassicAudioMixer& mixer,
    const ClassicStoryScript& story,
    const MatchContent& content,
    const MatchRuntimeState& state,
    ClassicViewportAspect asp,
    ClassicCameraMode cam,
    bool is_rtl,
    const ClassicNameBankOverride* names,
    const ClassicNameBankOverride* en_names = nullptr,
    const ClassicNameBankOverride* ja_names = nullptr) {
    const std::string mod_json=build_classic_host_mod_pack_self_check_json(
        minfo,spr,mixer,state,asp,cam,is_rtl);
    return build_classic_all_self_checks_report(
        spr,mixer,mod_json,story,content,state,asp,cam,is_rtl,names,en_names,ja_names).json;
}

struct SdlSelfCheckHeap {
    ClassicAudioMixer mixer;
    ClassicStoryScript story;
    MatchContent content;
    MatchRuntimeState state;
};
struct SdlSelfCheckGuard {
    SdlSelfCheckHeap* p;
    ~SdlSelfCheckGuard(){ delete p; }
};

bool try_run_sdl_standalone_self_check(int argc,char** argv) {
    if(argc!=2)return false;
    const std::string_view opt=argv[1];
    if(opt=="--campaign-self-check") {
        SdlSelfCheckGuard g{new SdlSelfCheckHeap()};
        std::cout<<format_classic_campaign_self_check_json(
            run_classic_campaign_self_check(g.p->content))<<'\n';
        return true;
    }
    if(opt=="--dub-self-check") {
        SdlSelfCheckGuard g{new SdlSelfCheckHeap()};
        g.p->story=build_default_classic_story_script();
        std::cout<<format_classic_dub_self_check_json(
            run_classic_dub_self_check(g.p->mixer,g.p->story))<<'\n';
        return true;
    }
    if(opt=="--ui-layout-self-check") {
        std::cout<<format_classic_ui_layout_self_check_json(
            run_classic_ui_layout_self_check())<<'\n';
        return true;
    }
    if(opt=="--chiptune-self-check") {
        std::cout<<format_classic_chiptune_self_check_json(
            run_classic_chiptune_self_check())<<'\n';
        return true;
    }
    if(opt=="--online-self-check") {
        std::cout<<run_classic_host_online_runtime_self_check_json()<<'\n';
        return true;
    }
    if(opt=="--sp-campaign-self-check") {
        std::cout<<run_classic_host_sp_campaign_self_check_json()<<'\n';
        return true;
    }
    if(opt=="--tutorial-self-check") {
        std::cout<<run_classic_host_tutorial_self_check_json()<<'\n';
        return true;
    }
    if(opt=="--achievements-self-check") {
        std::cout<<run_classic_host_achievements_self_check_json()<<'\n';
        return true;
    }
    if(opt=="--sp-menu-self-check") {
        std::cout<<run_classic_host_sp_menu_polish_self_check_json()<<'\n';
        return true;
    }
    if(opt=="--weather-self-check") {
        std::cout<<run_classic_host_weather_cycle_self_check_json()<<'\n';
        return true;
    }
    if(opt=="--first-run-self-check") {
        std::cout<<run_classic_host_first_run_config_self_check_json()<<'\n';
        return true;
    }
    if(opt=="--audio-director-self-check") {
        std::cout<<run_classic_host_audio_director_self_check_json()<<'\n';
        return true;
    }
    if(opt=="--anim-timeline-self-check") {
        std::cout<<run_classic_host_anim_timeline_self_check_json()<<'\n';
        return true;
    }
    if(opt=="--self-check-all") {
        SdlSelfCheckGuard g{new SdlSelfCheckHeap()};
        g.p->story=build_default_classic_story_script();
        const ClassicModPackSelfCheckManifestInfo minfo{};
        std::cout<<build_sdl_all_self_checks_json(
            minfo,nullptr,g.p->mixer,g.p->story,g.p->content,g.p->state,
            ClassicViewportAspect::aspect_4_3,ClassicCameraMode::fit_pitch,false,nullptr)<<'\n';
        return true;
    }
    return false;
}
}

int main(int argc,char** argv) {
    try {
        if(try_run_sdl_standalone_self_check(argc,argv)) {
            return 0;
        }
        auto options=parse(argc,argv);
        auto match=std::make_unique<Match>();
        load(*match,options);
        if(!options.zero_cli && !options.render && !options.self_check_all &&
           !options.sprite_pack_self_check && !options.audio_pack_self_check &&
           !options.chiptune_self_check && !options.online_self_check &&
           !options.sp_campaign_self_check && !options.tutorial_self_check &&
           !options.achievements_self_check && !options.sp_menu_self_check &&
           !options.weather_self_check && !options.first_run_self_check &&
           !options.audio_director_self_check && !options.anim_timeline_self_check &&
           !options.mod_pack_self_check && !options.story_self_check &&
           !options.campaign_self_check && !options.dub_self_check &&
           !options.ui_layout_self_check) {
            const auto env=capture_host_pc_discovery_environment(
                options.argv0_utf8.empty() ? "captain-classic-sdl" : options.argv0_utf8.c_str());
            match->user_config_path=match->extras.has_save_directory()
                ? ((*match->extras.save_directory())/kClassicUserConfigFilename)
                : resolve_classic_config_storage_path(env).config_file;
            match->user_config=load_classic_user_config_with_fallback(match->user_config_path).config;
            if(options.ct2_cinematic || options.ct2_preview_scene!=ClassicCt2SceneKind::none) {
                match->ct2_cinematic_enabled=true;
                match->ct2_preview_scene=options.ct2_preview_scene;
            } else if(options.ct2_cinematic_explicit_off) {
                match->ct2_cinematic_enabled=false;
                match->ct2_preview_scene=ClassicCt2SceneKind::none;
            } else {
                match->ct2_cinematic_enabled=match->user_config.ct2_split_view_default;
            }
            reload_classic_sdl_graphics_from_config(*match,&options);
        }
        if(options.dump_live_scene_json) {
            const auto jopts=build_classic_sdl_snapshot_json_opts(*match);
            const ClassicSpritePackRenderer* spr=match->sprite_renderer ? &*match->sprite_renderer : nullptr;
            if(!write_classic_live_scene_snapshot_json_atomic(
                   *options.dump_live_scene_json,match->view_state(),jopts,spr)) {
                throw std::runtime_error("Failed to write live scene snapshot JSON");
            }
            return 0;
        }
        if(options.sprite_pack_self_check) {
            const ClassicSpritePackRenderer* spr=match->sprite_renderer ? &*match->sprite_renderer : nullptr;
            const ClassicViewportAspect asp=match->display_width>1000
                ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
            std::cout<<build_classic_host_sprite_pack_self_check_json(
                spr,match->view_state(),asp,options.camera_mode,match->language==ClassicLanguage::arabic)<<'\n';
            return 0;
        }
        if(options.audio_pack_self_check) {
            std::cout<<format_classic_audio_pack_self_check_json(
                run_classic_audio_pack_self_check(match->audio_mixer))<<'\n';
            return 0;
        }
        if(options.chiptune_self_check) {
            std::cout<<format_classic_chiptune_self_check_json(
                run_classic_chiptune_self_check())<<'\n';
            return 0;
        }
        if(options.online_self_check) {
            std::cout<<run_classic_host_online_runtime_self_check_json()<<'\n';
            return 0;
        }
        if(options.sp_campaign_self_check) {
            std::cout<<run_classic_host_sp_campaign_self_check_json()<<'\n';
            return 0;
        }
        if(options.tutorial_self_check) {
            std::cout<<run_classic_host_tutorial_self_check_json()<<'\n';
            return 0;
        }
        if(options.achievements_self_check) {
            std::cout<<run_classic_host_achievements_self_check_json()<<'\n';
            return 0;
        }
        if(options.sp_menu_self_check) {
            std::cout<<run_classic_host_sp_menu_polish_self_check_json()<<'\n';
            return 0;
        }
        if(options.weather_self_check) {
            std::cout<<run_classic_host_weather_cycle_self_check_json()<<'\n';
            return 0;
        }
        if(options.first_run_self_check) {
            std::cout<<run_classic_host_first_run_config_self_check_json()<<'\n';
            return 0;
        }
        if(options.audio_director_self_check) {
            std::cout<<run_classic_host_audio_director_self_check_json()<<'\n';
            return 0;
        }
        if(options.anim_timeline_self_check) {
            std::cout<<run_classic_host_anim_timeline_self_check_json()<<'\n';
            return 0;
        }
        if(options.mod_pack_self_check) {
            ClassicModPackSelfCheckManifestInfo minfo{};
            minfo.has_mod=match->mod_manager.has_mod();
            minfo.has_scripts=match->mod_manager.has_scripts();
            minfo.has_ruleset=match->mod_manager.ruleset().has_value();
            minfo.manifest=match->mod_manager.manifest();
            minfo.active_shader_preset=match->extras.shader().name;
            const ClassicSpritePackRenderer* spr=match->sprite_renderer ? &*match->sprite_renderer : nullptr;
            const ClassicViewportAspect asp=match->display_width>1000
                ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
            std::cout<<build_classic_host_mod_pack_self_check_json(
                minfo,spr,match->audio_mixer,match->view_state(),asp,
                options.camera_mode,match->language==ClassicLanguage::arabic)<<'\n';
            return 0;
        }
        if(options.story_self_check) {
            std::cout<<format_classic_story_self_check_json(
                run_classic_story_self_check(match->story.script()))<<'\n';
            return 0;
        }
        if(options.campaign_self_check) {
            std::cout<<format_classic_campaign_self_check_json(
                run_classic_campaign_self_check(match->content))<<'\n';
            return 0;
        }
        if(options.dub_self_check) {
            std::cout<<format_classic_dub_self_check_json(
                run_classic_dub_self_check(
                    match->audio_mixer,
                    match->story.script(),
                    match->mod_manager.name_overrides(ClassicLanguage::english),
                    match->mod_manager.name_overrides(ClassicLanguage::arabic),
                    match->mod_manager.name_overrides(ClassicLanguage::japanese)))<<'\n';
            return 0;
        }
        if(options.ui_layout_self_check) {
            std::cout<<format_classic_ui_layout_self_check_json(
                run_classic_ui_layout_self_check())<<'\n';
            return 0;
        }
        if(options.self_check_all) {
            ClassicModPackSelfCheckManifestInfo minfo{};
            minfo.has_mod=match->mod_manager.has_mod();
            minfo.has_scripts=match->mod_manager.has_scripts();
            minfo.has_ruleset=match->mod_manager.ruleset().has_value();
            minfo.manifest=match->mod_manager.manifest();
            minfo.active_shader_preset=match->extras.shader().name;
            const ClassicSpritePackRenderer* spr=match->sprite_renderer ? &*match->sprite_renderer : nullptr;
            const ClassicViewportAspect asp=match->display_width>1000
                ? ClassicViewportAspect::aspect_16_9 : ClassicViewportAspect::aspect_4_3;
            const bool is_rtl=(match->language==ClassicLanguage::arabic);
            std::cout<<build_sdl_all_self_checks_json(
                minfo,spr,match->audio_mixer,match->story.script(),
                match->content,match->view_state(),asp,options.camera_mode,is_rtl,
                match->mod_manager.name_overrides(ClassicLanguage::arabic),
                match->mod_manager.name_overrides(ClassicLanguage::english),
                match->mod_manager.name_overrides(ClassicLanguage::japanese))<<'\n';
            return 0;
        }
        SDL_SetMainReady();
        const Uint32 init_flags=SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | (match->no_audio ? 0u : SDL_INIT_AUDIO);
        if(SDL_Init(init_flags)!=0) {
            if(SDL_Init(SDL_INIT_VIDEO)!=0)throw std::runtime_error(SDL_GetError());
        }
        struct Quit {~Quit(){SDL_Quit();}} quit;
        match->extras.set_render_check_active(options.render.has_value());
        if(options.render) {render_check(options,*match);return 0;}
        return play(options,*match);
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
