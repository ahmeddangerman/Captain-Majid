#pragma once

#include "captain/match_client.hpp"
#include "captain/playback_control.hpp"
#include <SDL_events.h>
#include <SDL_gamecontroller.h>
#include <array>

namespace captain {

inline std::optional<PlaybackControl> playback_control(SDL_Scancode key) {
    switch(key) {
    case SDL_SCANCODE_SPACE:return PlaybackControl::toggle;
    case SDL_SCANCODE_LEFT:return PlaybackControl::backward_second;
    case SDL_SCANCODE_RIGHT:return PlaybackControl::forward_second;
    case SDL_SCANCODE_DOWN:return PlaybackControl::backward_tick;
    case SDL_SCANCODE_UP:return PlaybackControl::forward_tick;
    case SDL_SCANCODE_PAGEUP:return PlaybackControl::previous_match_event;
    case SDL_SCANCODE_PAGEDOWN:return PlaybackControl::next_match_event;
    case SDL_SCANCODE_HOME:return PlaybackControl::first;
    case SDL_SCANCODE_END:return PlaybackControl::last;
    default:return std::nullopt;
    }
}

struct PracticeSdlInput {
    bool paused=false;
    bool running=true;
    bool local_versus=false;

    ClientButtonSample take(bool away=false) { return players_[away].buttons.take(); }
    ClientButtonSample take(const MatchRuntimeState& state) { return players_[0].buttons.take(state); }

    void clear() {
        for(auto& player:players_) {
            player.buttons.clear();
            player.keyboard=player.controller_buttons=player.stick=player.pointer=0;
        }
    }

    void pointer(std::uint8_t mask,bool away=false) {
        auto& player=players_[away];
        player.set_source(player.pointer,mask & (0xc0 | 0x0f));
    }

    void set_socd(bool enabled) {
        for(auto& player:players_) {
            const auto before=player.held();
            player.socd=enabled;
            const auto after=player.held();
            player.buttons.release(before & ~after);
            player.buttons.press(after & ~before);
        }
    }

    bool active() const { return focused_ && !background_; }
    void toggle_pause() {
        paused=!paused;
        clear();
    }

    void select_controller(std::optional<SDL_JoystickID> id,bool away=false) {
        auto& player=players_[away];
        if(id==player.controller)return;
        clear_controller(away);
        player.controller=id;
    }

    void clear_controller(bool away=false) {
        auto& player=players_[away];
        const auto cancelled=(player.controller_buttons | player.stick) & ~(player.keyboard | player.pointer);
        player.controller_buttons=player.stick=0;
        player.start_down=false;
        player.buttons.cancel(cancelled);
    }

    bool from_controller(SDL_JoystickID id,bool away=false) const { return players_[away].controller==id; }

    void begin_event_batch() { start_handled_=false; }

    void handle(const SDL_Event& event,bool allow_pause=true) {
        switch(event.type) {
        case SDL_QUIT:
            running=false;
            break;
        case SDL_APP_WILLENTERBACKGROUND:
        case SDL_APP_DIDENTERBACKGROUND:
            background_=true;
            suspend();
            break;
        case SDL_APP_DIDENTERFOREGROUND:
            background_=false;
            break;
        case SDL_WINDOWEVENT:
            if(event.window.event==SDL_WINDOWEVENT_FOCUS_LOST || event.window.event==SDL_WINDOWEVENT_MINIMIZED) {
                focused_=false;
                suspend();
            }
            if(event.window.event==SDL_WINDOWEVENT_FOCUS_GAINED)focused_=true;
            break;
        case SDL_KEYMAPCHANGED:
            for(auto& player:players_) {
                player.buttons.cancel(player.keyboard & ~(player.controller_buttons | player.stick | player.pointer));
                player.keyboard=0;
            }
            break;
        case SDL_KEYUP:
            handle_key(event.key.keysym,false);
            break;
        case SDL_KEYDOWN:
            if(event.key.repeat || !active())break;
            if(event.key.keysym.scancode==SDL_SCANCODE_ESCAPE)running=false;
            else if(event.key.keysym.scancode==SDL_SCANCODE_SPACE) {
                if(allow_pause)toggle_pause();
            } else if(!paused) {
                handle_key(event.key.keysym,true);
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
            if(auto* player=controller_player(event.cbutton.which); active() && player)
                handle_controller_button(*player,event.cbutton.button,event.type==SDL_CONTROLLERBUTTONDOWN,allow_pause);
            break;
        case SDL_CONTROLLERAXISMOTION:
            if(auto* player=controller_player(event.caxis.which); active() && player && !paused) {
                if(event.caxis.axis==SDL_CONTROLLER_AXIS_LEFTX)player->set_stick(event.caxis.value,2,1);
                if(event.caxis.axis==SDL_CONTROLLER_AXIS_LEFTY)player->set_stick(event.caxis.value,8,4);
            }
            break;
        default:break;
        }
    }

private:
    struct Player {
        ClientButtons buttons;
        std::optional<SDL_JoystickID> controller;
        std::uint8_t keyboard=0,controller_buttons=0,stick=0,pointer=0;
        bool start_down=false;
        bool socd=false;

        std::uint8_t held() const {
            std::uint8_t raw=keyboard | controller_buttons | stick | pointer;
            if(socd) {
                if((raw&0x03u)==0x03u)raw=static_cast<std::uint8_t>(raw&~0x03u);
                if((raw&0x0Cu)==0x0Cu)raw=static_cast<std::uint8_t>(raw&~0x0Cu);
            }
            return raw;
        }
        void set_source(std::uint8_t& source,std::uint8_t value) {
            const auto before=held();
            source=value;
            const auto after=held();
            buttons.release(before & ~after);
            buttons.press(after & ~before);
        }

        void set_stick(Sint16 value,std::uint8_t negative,std::uint8_t positive) {
            constexpr int engage=15000,release=9000;
            const auto negative_threshold=(stick & negative) ? release : engage;
            const auto positive_threshold=(stick & positive) ? release : engage;
            auto directions=static_cast<std::uint8_t>(stick & ~(negative | positive));
            if(value<=-negative_threshold)directions |= negative;
            if(value>=positive_threshold)directions |= positive;
            set_source(stick,directions);
        }
    };

    std::array<Player,2> players_;
    bool focused_=true,background_=false,start_handled_=false;

    void suspend() {
        paused=true;
        clear();
        for(auto& player:players_)player.start_down=false;
    }

    Player* controller_player(SDL_JoystickID id) {
        if(from_controller(id))return &players_.front();
        if(local_versus && from_controller(id,true))return &players_.back();
        return nullptr;
    }

    void handle_key(SDL_Keysym key,bool down) {
        auto& home=players_.front();
        const auto mask=key_mask(key);
        home.set_source(home.keyboard,down ? home.keyboard | mask : home.keyboard & ~mask);
        if(local_versus) {
            auto& away=players_.back();
            const auto away_mask=away_key_mask(key);
            away.set_source(away.keyboard,down ? away.keyboard | away_mask : away.keyboard & ~away_mask);
        }
    }

    void handle_controller_button(Player& player,Uint8 button,bool down,bool allow_pause) {
        if(button==SDL_CONTROLLER_BUTTON_START) {
            if(down && !player.start_down && allow_pause && !start_handled_) {
                toggle_pause();
                start_handled_=true;
            }
            player.start_down=down;
            return;
        }
        const auto mask=controller_mask(button);
        if(!down)player.set_source(player.controller_buttons,player.controller_buttons & ~mask);
        else if(!paused)player.set_source(player.controller_buttons,player.controller_buttons | mask);
    }

    static std::uint8_t controller_mask(Uint8 button) {
        switch(button) {
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:return 1;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:return 2;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:return 4;
        case SDL_CONTROLLER_BUTTON_DPAD_UP:return 8;
        case SDL_CONTROLLER_BUTTON_B:return 64;
        case SDL_CONTROLLER_BUTTON_A:return 128;
        default:return 0;
        }
    }

    static SDL_Keycode latin_key(SDL_Keysym key) {
        // Use the printed Latin letter positions on non-Latin layouts.
        const bool non_latin=key.sym==SDLK_UNKNOWN || (key.sym>=0x80 && key.sym<SDLK_SCANCODE_MASK);
        if(non_latin && key.scancode>=SDL_SCANCODE_A && key.scancode<=SDL_SCANCODE_Z)
            return SDLK_a+key.scancode-SDL_SCANCODE_A;
        return key.sym;
    }

    static std::uint8_t away_key_mask(SDL_Keysym key) {
        switch(latin_key(key)) {
        case SDLK_d:return 1;
        case SDLK_a:return 2;
        case SDLK_s:return 4;
        case SDLK_w:return 8;
        case SDLK_f:return 64;
        case SDLK_g:return 128;
        default:return 0;
        }
    }

    static std::uint8_t key_mask(SDL_Keysym key) {
        const auto symbol=latin_key(key);
        if(symbol==SDLK_x)return 64;
        if(symbol==SDLK_z)return 128;
        switch(key.scancode) {
        case SDL_SCANCODE_RIGHT:return 1;
        case SDL_SCANCODE_LEFT:return 2;
        case SDL_SCANCODE_DOWN:return 4;
        case SDL_SCANCODE_UP:return 8;
        default:break;
        }
        return 0;
    }
};

}
