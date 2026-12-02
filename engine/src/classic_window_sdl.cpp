#define SDL_MAIN_HANDLED
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/restart_execution_provider.hpp"
#include "classic_match_playback.hpp"
#include "classic_match_recording.hpp"
#include "match_display_aspect.hpp"
#include "practice_input_sdl.hpp"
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
constexpr std::array<const char*,4> directions{"Right","Left","Down","Up"};

void advance_tick_deadline(Clock::time_point& next,Clock::time_point now) {
    next+=tick_period;
    // Retain ordinary scheduling jitter, but do not replay a long stall as an
    // unbounded burst of gameplay/replay ticks.
    if(now-next>tick_period*4)next=now+tick_period;
}

struct Options {
    fs::path pack;
    std::optional<fs::path> resume,watch,distance,velocity,record,render,restart_provider;
    std::optional<std::uint64_t> replay_sequence;
    std::uint32_t seed=3;
    int width=960;
};

Options parse(int argc,char** argv) {
    if(argc<3)throw std::invalid_argument(
        "Usage: captain-classic-sdl PACK --first-match --distance FILE --velocity FILE [--seed N]\n"
        "       captain-classic-sdl PACK --resume SAVE [--distance FILE] [--velocity FILE]\n"
        "       captain-classic-sdl PACK --watch DIRECTORY [--at-sequence N] [--distance FILE] [--velocity FILE]\n"
        "       Optional: --aspect 4:3|16:9 --record NEW_DIRECTORY --restart-provider PACK");
    Options result;
    result.pack=fs::u8path(argv[1]);
    int i=3;
    const std::string_view mode=argv[2];
    if(mode=="--resume" && i<argc)result.resume=fs::u8path(argv[i++]);
    else if(mode=="--watch" && i<argc)result.watch=fs::u8path(argv[i++]);
    else if(mode!="--first-match")throw std::invalid_argument("Choose --first-match, --resume SAVE or --watch DIRECTORY");
    bool have_seed=false,have_aspect=false;
    while(i<argc) {
        const std::string option=argv[i++];
        if(i==argc)throw std::invalid_argument("Missing value for "+option);
        const std::string_view value=argv[i++];
        if(option=="--distance" && !result.distance)result.distance=fs::u8path(value);
        else if(option=="--velocity" && !result.velocity)result.velocity=fs::u8path(value);
        else if(option=="--restart-provider" && !result.restart_provider)result.restart_provider=fs::u8path(value);
        else if(option=="--record" && !result.record)result.record=fs::u8path(value);
        else if(option=="--render-check" && !result.render)result.render=fs::u8path(value);
        else if(option=="--aspect" && !have_aspect) {
            result.width=frame_match_display({960,height},parse_match_display_aspect(value)).width;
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
    return result;
}

std::string bytes(const fs::path& path) {
    std::ifstream stream(path,std::ios::binary);
    if(!stream)throw std::runtime_error("Cannot open "+path.u8string());
    std::string data{std::istreambuf_iterator<char>(stream),{}};
    if(stream.bad())throw std::runtime_error("Cannot read "+path.u8string());
    return data;
}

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

    const MatchRuntimeState& view_state() const { return playback ? playback->state() : state; }
};

void load(Match& match,const Options& options) {
    // Presentation is window-local evidence, never restored from a save.
    match.presented_placeholder.reset();
    const auto pack=bytes(options.pack);
    std::optional<std::string> distance,velocity;
    if(options.distance)distance=bytes(*options.distance);
    if(options.velocity)velocity=bytes(*options.velocity);
    match.identity=match_content_identity(pack,distance,velocity);
    if(options.resume) {
        std::ifstream saved(*options.resume,std::ios::binary);
        if(!saved)throw std::runtime_error("Cannot open match save");
        match.state=load_match_save(saved,match.identity);
    }
    std::istringstream pack_file(pack);
    match.content.data=load_shot_content(pack_file);
    match.content.restart_execution_provider.reset();
    if(options.restart_provider)
        match.content.restart_execution_provider=load_restart_execution_provider(pack,bytes(*options.restart_provider));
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
}

struct LiveInput {
    ClientButtonSample keys;
    MatchInput action;
};

std::optional<LiveInput> take_live_input(Match& match,PracticeSdlInput& input) {
    const auto& state=match.state;
    const bool pending=is_placeholder_presentation_pending(state.session.phase);
    const auto& shown=match.presented_placeholder;
    const bool presented=pending && shown && shown->phase==state.session.phase && shown->sequence==state.last_sequence;
    if(pending && !presented) {
        match.presented_placeholder.reset();
        return std::nullopt; // Preserve queued button edges until presentation.
    }
    const auto keys=input.take(state);
    match.presented_placeholder.reset(); // A presented frame can acknowledge once.
    return LiveInput{keys,client_input(state,keys.held,keys.pressed,presented)};
}

struct Panel {
    std::string title;
    std::vector<std::string> lines;
};

template<class Name>
void menu(Panel& panel,const std::array<std::uint8_t,4>& values,std::optional<unsigned> selected,Name name) {
    for(unsigned i=0;i<directions.size();++i) {
        const std::string marker=(selected==i ? "> " : "  ");
        panel.lines.push_back(marker+directions[i]+"  "+name(values[i]));
    }
}

std::optional<unsigned> selected_direction(std::uint8_t cursor) {
    if(cursor & 128u)return cursor & 3u;
    return std::nullopt;
}

bool aiming(const PhaseSessionState& session) {
    return session.phase==FieldSessionPhase::ordinary_human_pass_target ||
           (session.phase==FieldSessionPhase::ordinary_pass_defender_compared && session.area_sequence_result==4);
}

Panel panel_for(const Match& match) {
    const auto& state=match.view_state();
    const auto& session=state.session;
    const auto& content=*match.content.data;
    const auto phase=session.phase;
    const auto& field=session.current.field;
    Panel panel;
    if(session.special_move_context && session.special_move_context->menu) {
        const auto& selected=*session.special_move_context->menu;
        panel.title=selected.stage==SpecialMoveMenuStage::denied?"Not enough stamina":"Choose a move";
        if(selected.stage==SpecialMoveMenuStage::choosing) {
            const unsigned first=selected.chooser.cursor>4?selected.chooser.cursor-4u:0u;
            const auto end=std::min<unsigned>(static_cast<unsigned>(selected.chooser.special_options.size()+1u),first+6u);
            for(unsigned i=first;i<end;++i)
                panel.lines.push_back(std::string(i==selected.chooser.cursor?"> ":"  ")+
                    (i?"Special move "+std::to_string(i):"Normal move"));
        }
    } else if(phase==FieldSessionPhase::human_action_menu && session.action && content.action_menu) {
        panel.title="Choose an action";
        const auto route=session.action->menu_route;
        if(route<content.action_menu->directions.size())
            menu(panel,content.action_menu->directions[route],selected_direction(session.action->cursor),
                 [](unsigned value){return value==0?"Shot":value==1?"Pass":value==255?"Unavailable":"Other action";});
    } else if(aiming(session)) {
        panel.title=state.target_chooser ? "Choose a teammate" : "Choose a pass target";
        if(state.target_chooser && session.ordinary_pass_candidates) {
            const auto& candidates=session.ordinary_pass_candidates->candidates;
            for(unsigned i=0;i<candidates.allied_count && i<candidates.ids.size();++i)
                panel.lines.push_back(std::string(i==state.target_chooser->index ? "> Player " : "  Player ")+
                                      std::to_string(candidates.ids[i]));
        } else panel.lines.push_back("Aim the gold cursor.");
    } else if(phase==FieldSessionPhase::keeper_presentation_pending && field.side==11 && session.action &&
              session.action->menu_route==4 && content.action_menu && content.action_menu->keeper_directions) {
        panel.title="Goalkeeper action";
        menu(panel,*content.action_menu->keeper_directions,selected_direction(session.action->cursor),
             [](unsigned value){return value==0?"Catch":value==1?"Punch":value==2?"Special save":value==255?"Unavailable":"Other action";});
    } else if((phase==FieldSessionPhase::keeper_area_defense_ready || phase==FieldSessionPhase::keeper_area_defense_poll) &&
              session.action && session.area_defense && session.scheduling && content.area_defense_menu) {
        panel.title="Choose a defense";
        const auto cursor=session.action->cursor;
        if(cursor>=field.selected_defenders)panel.lines.push_back("Defenders set. Press Z.");
        else {
            const auto id=session.scheduling->selected_ids[cursor];
            const auto& content_menu=*content.area_defense_menu;
            const auto* choices=id ? &content_menu.directions[session.action->menu_route==1 ? 1 : 2] :
                (content_menu.home_keeper_directions ? &*content_menu.home_keeper_directions : nullptr);
            panel.lines.push_back(id ? "Defender "+std::to_string(id) : "Goalkeeper");
            if(choices) {
                const auto action=session.area_defense->actions[cursor];
                const auto found=std::find(choices->begin(),choices->end(),action);
                menu(panel,*choices,action==255 ? std::nullopt : std::optional<unsigned>(found-choices->begin()),
                     [](unsigned value){return value==255 ? std::string("Unavailable") : "Action "+std::to_string(value);});
            }
        }
    } else if(phase==FieldSessionPhase::field_contact_pending && state.defense_menu &&
              state.defense_menu->stage==MatchDefenseStage::polling && content.area_defense_menu) {
        panel.title="Choose a defense";
        const auto& defense=*state.defense_menu;
        if(defense.poll.cursor>=defense.defender_count)panel.lines.push_back("Defenders set. Press Z.");
        else {
            panel.lines.push_back("Defender "+std::to_string(defense.poll.cursor+1)+" of "+std::to_string(defense.defender_count));
            const auto& choices=content.area_defense_menu->directions[0];
            const auto action=defense.poll.defense.actions[defense.poll.cursor];
            const auto found=std::find(choices.begin(),choices.end(),action);
            menu(panel,choices,action==255 ? std::nullopt : std::optional<unsigned>(found-choices.begin()),
                 [](unsigned value){return value==6?"Skip":value==255?"Unavailable":"Other action";});
        }
    } else if(const auto player=open_play_player(state)) {
        panel.title=field.side==0 ? "Your possession" : "Opponent possession";
        panel.lines.push_back("You control player "+std::to_string(*player));
    } else if(phase>=FieldSessionPhase::observed_period_display && phase<=FieldSessionPhase::observed_interval_restart)
        panel.title="Halftime";
    else if(phase>=FieldSessionPhase::goal_kickoff_pending && phase<=FieldSessionPhase::kickoff_control_pending)
        panel.title="Kickoff";
    else if(phase==FieldSessionPhase::goal_celebration_pending)panel.title="Goal";
    else panel.title="Play in progress";
    return panel;
}

void outline(SDL_Renderer* renderer,SDL_Rect rect,SDL_Color color) {
    SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,255);
    SDL_RenderDrawRect(renderer,&rect);
}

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

void draw(SDL_Renderer* renderer,int width,const Match& match,bool paused,const std::string& message,bool recording) {
    const auto& state=match.view_state();
    const auto& session=state.session;
    const auto& field=session.current.field;
    const int pitch_width=std::min(width-334,860);
    const SDL_Rect pitch{26,144,pitch_width,pitch_width*3/5};
    auto px=[&](int x){return pitch.x+(x-48)*pitch.w/160;};
    auto py=[&](int y){return pitch.y+(y-80)*pitch.h/96;};
    const int side=pitch.x+pitch.w+25;
    SDL_SetRenderDrawColor(renderer,230,236,224,255);
    SDL_RenderClear(renderer);
    fill(renderer,0,0,width,110,ink);
    text(renderer,"Classic",26,22,4,paper);
    text(renderer,match.playback ? "Replay" : "Development match",28,69,2,paper);
    if(match.playback && match.playback->legacy_recorded_rules())
        text(renderer,"Older recording",28,91,2,paper);
    const auto score=session.score ? std::to_string(session.score->left_goals)+" : "+std::to_string(session.score->right_goals) : "? : ?";
    text(renderer,score,width/2-66,33,4,paper);
    text(renderer,"Clock "+std::to_string(session.current.clock.remaining),width-213,40,3,paper);
    fill(renderer,pitch.x,pitch.y,pitch.w,pitch.h,grass);
    for(int i=0;i<10;i+=2)
        fill(renderer,pitch.x+i*pitch.w/10,pitch.y,(i+1)*pitch.w/10-i*pitch.w/10,pitch.h,{39,113,77,255});
    outline(renderer,pitch,paper);
    fill(renderer,pitch.x+pitch.w/2,pitch.y,2,pitch.h,paper);
    const int area_w=pitch.w/7,area_h=pitch.h*2/5;
    outline(renderer,{pitch.x,pitch.y+(pitch.h-area_h)/2,area_w,area_h},paper);
    outline(renderer,{pitch.x+pitch.w-area_w,pitch.y+(pitch.h-area_h)/2,area_w,area_h},paper);
    const auto controlled=open_play_player(state);
    for(std::uint8_t id=1;id<=21;++id) {
        if(id==11)continue;
        const auto& p=field.motion[field_motion_index(id)];
        const int x=p.x>>8,y=p.y>>8;
        if(x<48 || x>208 || y<80 || y>176)continue;
        const int sx=px(x),sy=py(y);
        if(id==field.ball_owner)disc(renderer,sx,sy,13,gold);
        disc(renderer,sx,sy,10,id<11?home:away);
        const auto number=std::to_string(id);
        text(renderer,number,sx-static_cast<int>(number.size())*3,sy-3,1,ink);
        if(controlled==id)outline(renderer,{sx-16,sy-16,33,33},paper);
    }
    if(aiming(session) && session.human_pass_cursor) {
        const int cell=*session.human_pass_cursor;
        outline(renderer,{px(cell/12*8+52)-14,py(cell%12*8+84)-14,29,29},gold);
    }
    const auto ball=match_ball_view(state);
    if(ball.x>=48 && ball.x<=208 && ball.y>=80 && ball.y<=176) {
        disc(renderer,px(ball.x),py(ball.y),5,ink);
        disc(renderer,px(ball.x),py(ball.y),3,paper);
    }
    if(is_placeholder_presentation_pending(session.phase)) {
        // Explicitly provisional, matching the native Windows client banner.
        fill(renderer,205,345,470,62,ink);
        const auto title=session.phase==FieldSessionPhase::route1_defender_presentation_pending
            ? "Defender announcement placeholder" : "Shot presentation placeholder";
        text(renderer,title,215,356,2,paper);
        text(renderer,"Original animation and timing pending",215,383,1,paper);
    }
    const auto panel=panel_for(match);
    text(renderer,panel.title,side,152,2,ink);
    for(std::size_t i=0;i<panel.lines.size();++i)
        text(renderer,panel.lines[i],side,196+static_cast<int>(i)*23,2,ink);
    if(match.playback) {
        const auto& replay=*match.playback;
        text(renderer,"Space play or pause",side,499,2,ink);
        text(renderer,"Up / Down step",side,527,2,ink);
        text(renderer,"Page Up / Down events",side,555,2,ink);
        text(renderer,"Home / End start or end",side,583,2,ink);
        const auto steps=std::to_string(state.last_sequence)+" / "+std::to_string(replay.last_sequence());
        text(renderer,steps,side,627,2,ink);
        if(const auto outcome=replay.pass_outcome()) {
            const auto label=outcome->kind==PassOutcomeKind::intercepted ? "Pass intercepted - Player " : "Pass received - Player ";
            fill(renderer,26,675,390,29,gold);
            fill(renderer,26,675,3,29,outcome->home_team ? home : away);
            text(renderer,label+std::to_string(outcome->player_number),38,681,2,ink);
        }
        return;
    }
    const bool pending_special=session.special_move_context && session.special_move_context->menu &&
        session.special_move_context->menu->stage!=SpecialMoveMenuStage::choosing;
    if(!pending_special && session.phase!=FieldSessionPhase::goal_celebration_pending) {
        text(renderer,"Arrows move or choose",side,499,2,ink);
        text(renderer,"X menu or back",side,527,2,ink);
        text(renderer,"Z confirm",side,555,2,ink);
    }
    text(renderer,"Space pause   Esc quit",side,583,2,ink);
    if(recording)text(renderer,"F5 save checkpoint",side,611,2,ink);
    if(paused || !message.empty()) {
        fill(renderer,0,664,width,56,ink);
        wrapped(renderer,message.empty()?"Paused. Press Space to continue.":message,26,681,width-52,2,paper);
    }
}

void present(SDL_Renderer* renderer,int width,Match& match,bool paused,const std::string& message,bool recording) {
    match.presented_placeholder.reset();
    draw(renderer,width,match,paused,message,recording);
    SDL_RenderPresent(renderer);
    if(!match.playback && is_placeholder_presentation_pending(match.state.session.phase))
        match.presented_placeholder=Match::PresentedPlaceholder{match.state.session.phase,match.state.last_sequence};
}

template<class T,void(*Destroy)(T*)>
using SdlPtr=std::unique_ptr<T,decltype(Destroy)>;

void render_check(const Options& options,const Match& match) {
    SdlPtr<SDL_Surface,SDL_FreeSurface> surface(SDL_CreateRGBSurfaceWithFormat(0,options.width,height,32,SDL_PIXELFORMAT_ARGB8888),SDL_FreeSurface);
    if(!surface)throw std::runtime_error(SDL_GetError());
    SdlPtr<SDL_Renderer,SDL_DestroyRenderer> renderer(SDL_CreateSoftwareRenderer(surface.get()),SDL_DestroyRenderer);
    if(!renderer)throw std::runtime_error(SDL_GetError());
    draw(renderer.get(),options.width,match,true,{},false);
    SDL_RenderPresent(renderer.get());
    // Keep CRT FILE handles inside this executable. SDL may use a different CRT.
    std::vector<unsigned char> bytes(static_cast<std::size_t>(options.width)*height*4+256);
    SdlPtr<SDL_RWops,SDL_FreeRW> stream(SDL_RWFromMem(bytes.data(),static_cast<int>(bytes.size())),SDL_FreeRW);
    if(!stream || SDL_SaveBMP_RW(surface.get(),stream.get(),0)!=0)
        throw std::runtime_error("Cannot encode render check");
    const auto length=SDL_RWtell(stream.get());
    if(length<=0 || static_cast<std::size_t>(length)>bytes.size())
        throw std::runtime_error("Cannot read render check length");
#ifdef _WIN32
    auto* file=_wfopen(options.render->c_str(),L"wbx");
#else
    auto* file=std::fopen(options.render->c_str(),"wbx");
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

int play(const Options& options,Match& match) {
    MatchDisplaySize size{options.width,height};
    SDL_Rect available{};
    if(SDL_GetDisplayUsableBounds(0,&available)==0)size=fit_match_display(size,{available.w,available.h});
    const auto replay=match.playback ? &*match.playback : nullptr;
    SdlPtr<SDL_Window,SDL_DestroyWindow> window(SDL_CreateWindow(replay ? "Classic Replay" : "Classic development match",SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,size.width,size.height,SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI),SDL_DestroyWindow);
    if(!window)throw std::runtime_error(SDL_GetError());
    SdlPtr<SDL_Renderer,SDL_DestroyRenderer> renderer(SDL_CreateRenderer(window.get(),-1,0),SDL_DestroyRenderer);
    if(!renderer || SDL_RenderSetLogicalSize(renderer.get(),options.width,height)!=0)throw std::runtime_error(SDL_GetError());
    std::optional<ClassicMatchRecording> recording;
    if(options.record)recording.emplace(*options.record,match.state,match.identity);
    PracticeSdlInput input;
    input.paused=true;
    bool stopped=false,redraw=true;
    std::string message;
    auto next=Clock::now()+tick_period;
    while(input.running) {
        SDL_Event event;
        input.begin_event_batch();
        while(SDL_PollEvent(&event)) {
            const auto was_paused=input.paused;
            input.handle(event,!stopped && !replay);
            if(input.paused!=was_paused) {
                next=Clock::now()+tick_period;
                if(!stopped)message.clear();
            }
            if(replay) {
                if(!input.active())replay->pause();
                else if(event.type==SDL_KEYDOWN) {
                    const auto command=playback_control(event.key.keysym.scancode);
                    if(command && !(event.key.repeat && *command==PlaybackControl::toggle)) {
                        replay->control(*command);
                        next=Clock::now()+tick_period;
                    }
                }
            }
            if(event.type==SDL_KEYDOWN && !event.key.repeat && event.key.keysym.scancode==SDL_SCANCODE_F5 && recording) {
                input.paused=true;
                input.clear();
                const auto file="checkpoint-"+std::to_string(match.state.last_sequence)+".cmjmatch";
                try {recording->save(file,match.state);message="Saved "+file+(stopped?". Match stopped.":". Press Space to continue.");}
                catch(const std::exception& e) {message=e.what();}
            }
            redraw=true;
        }
        if(!input.running)break;
        if(replay && replay->playing() && Clock::now()>=next) {
            advance_tick_deadline(next,Clock::now());
            replay->advance(1);
            redraw=true;
        } else if(!replay && !input.paused && Clock::now()>=next) {
            advance_tick_deadline(next,Clock::now());
            ClientButtonSample keys{};
            bool attempted=false;
            std::string detail;
            try {
                if(const auto selected=take_live_input(match,input)) {
                    keys=selected->keys;
                    attempted=true;
                    auto result=step_match(match.state,selected->action,match.content);
                    if(result.unsupported) {
                        message=std::string("Play stopped: ")+capability_name(*result.unsupported);
                        detail=std::move(result.diagnostic);
                    } else match.state=std::move(result.state);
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
        if(redraw) {
            present(renderer.get(),options.width,match,input.paused,message,recording.has_value());
            redraw=false;
        }
        SDL_Delay(4);
    }
    if(recording)recording->save("end.cmjmatch",match.state);
    return 0;
}
}

int main(int argc,char** argv) {
    try {
        const auto options=parse(argc,argv);
        auto match=std::make_unique<Match>();
        load(*match,options);
        SDL_SetMainReady();
        if(SDL_Init(SDL_INIT_VIDEO)!=0)throw std::runtime_error(SDL_GetError());
        struct Quit {~Quit(){SDL_Quit();}} quit;
        if(options.render) {render_check(options,*match);return 0;}
        return play(options,*match);
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
