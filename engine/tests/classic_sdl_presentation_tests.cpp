// Include the actual frontend so this portable test exercises its SDL draw and
// live-input gate without adding test-only switches to the player executable.
#include <cstring>
#define main classic_sdl_player_main
#include "../src/classic_window_sdl.cpp"
#undef main

namespace {
void require(bool condition,const char* reason) {
    if(!condition)throw std::runtime_error(reason);
}

SDL_Color pixel(SDL_Surface* surface,int x,int y) {
    const auto* row=static_cast<const std::uint8_t*>(surface->pixels)+y*surface->pitch;
    std::uint32_t value=0;
    std::memcpy(&value,row+x*4,4);
    SDL_Color result{};
    SDL_GetRGBA(value,surface->format,&result.r,&result.g,&result.b,&result.a);
    return result;
}

bool same_rgb(SDL_Color a,SDL_Color b) { return a.r==b.r && a.g==b.g && a.b==b.b; }

void check_deadlines() {
    const Clock::time_point origin{};
    auto next=origin+std::chrono::milliseconds(50);
    for(int i=0;i<200;++i)advance_tick_deadline(next,next+std::chrono::milliseconds(3));
    require(next==origin+std::chrono::milliseconds(10050),"Normal timer jitter accumulated as frame drift");
    next=origin+std::chrono::milliseconds(50);
    advance_tick_deadline(next,origin+std::chrono::milliseconds(175));
    require(next==origin+std::chrono::milliseconds(100),"Short timer stall discarded the original tick schedule");
    advance_tick_deadline(next,origin+std::chrono::seconds(10));
    require(next==origin+std::chrono::milliseconds(10050),"Long timer stall left an unbounded tick backlog");
    advance_tick_deadline(next,origin+std::chrono::milliseconds(10054));
    require(next==origin+std::chrono::milliseconds(10100),"Timer did not resume its cadence after a stall");
}
}

int main(int argc,char** argv) {
    try {
        require(argc==3,"Expected synthetic pack and match-save paths");
        check_deadlines();
        Options options;
        options.pack=fs::u8path(argv[1]);
        options.resume=fs::u8path(argv[2]);
        auto match=std::make_unique<Match>();
        load(*match,options);
        SDL_SetMainReady();
        require(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
        struct Quit {~Quit(){SDL_Quit();}} quit;
        SdlPtr<SDL_Surface,SDL_FreeSurface> surface(SDL_CreateRGBSurfaceWithFormat(0,960,height,32,SDL_PIXELFORMAT_ARGB8888),SDL_FreeSurface);
        require(static_cast<bool>(surface),SDL_GetError());
        SdlPtr<SDL_Renderer,SDL_DestroyRenderer> renderer(SDL_CreateSoftwareRenderer(surface.get()),SDL_DestroyRenderer);
        require(static_cast<bool>(renderer),SDL_GetError());
        for(const auto phase:{FieldSessionPhase::route1_shot_presentation_pending,FieldSessionPhase::route1_defender_presentation_pending}) {
            load(*match,options);
            match->state.session.phase=phase;
            PracticeSdlInput input;
            input.pointer(128);
            require(!take_live_input(*match,input),"Unpresented placeholder consumed a gameplay input");
            require(!take_live_input(*match,input),"Waiting twice bypassed the presentation gate");
            draw(renderer.get(),960,*match,false,{},false);
            require(!take_live_input(*match,input),"Drawing without SDL_RenderPresent acknowledged a placeholder");
            present(renderer.get(),960,*match,false,{},false);
            // The banner must visibly cover the pitch, not only change a title.
            require(same_rgb(pixel(surface.get(),207,347),ink),"Pending placeholder banner was not drawn");
            bool lettering=false;
            for(int y=356;y<386 && !lettering;++y)
                for(int x=215;x<665;++x)
                    if(same_rgb(pixel(surface.get(),x,y),paper)) {lettering=true;break;}
            require(lettering,"Pending placeholder banner has no visible lettering");
            const auto selected=take_live_input(*match,input);
            require(selected && selected->keys.held==128 && selected->keys.pressed==128,
                    "Blocked presentation discarded a queued button edge");
            require(selected->action.kind==MatchInputKind::presentation_complete &&
                    selected->action.sequence==match->state.last_sequence+1 &&
                    !selected->action.held && !selected->action.pressed,
                    "Presented placeholder did not produce a neutral presentation acknowledgement");
            require(!take_live_input(*match,input),"A presented frame acknowledged more than once");

            present(renderer.get(),960,*match,false,{},false);
            ++match->state.last_sequence;
            require(!take_live_input(*match,input),"A new state reused the previous sequence's presented frame");
            --match->state.last_sequence;
            require(!take_live_input(*match,input),"Returning to an old sequence revived stale presentation evidence");

            present(renderer.get(),960,*match,false,{},false);
            match->state.session.phase=phase==FieldSessionPhase::route1_shot_presentation_pending
                ? FieldSessionPhase::route1_defender_presentation_pending : FieldSessionPhase::route1_shot_presentation_pending;
            require(!take_live_input(*match,input),"A different pending phase reused a presented frame");
            match->state.session.phase=phase;
            require(!take_live_input(*match,input),"Returning to an old phase revived stale presentation evidence");

            present(renderer.get(),960,*match,false,{},false);
            load(*match,options);
            match->state.session.phase=phase;
            require(!take_live_input(*match,input),"Reloading a state restored stale presentation evidence");

            match->state.session.phase=FieldSessionPhase::ordinary_human_pass_target;
            present(renderer.get(),960,*match,false,{},false);
            match->state.session.phase=phase;
            require(!take_live_input(*match,input),"An ordinary field frame acknowledged a pending placeholder");
        }
        std::cout<<"Classic SDL presentation checks passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
