#pragma once

#include "captain/match_client.hpp"
#include <windows.h>
#include <xinput.h>
#include <array>
#include <chrono>
#include <optional>

namespace captain {

class PracticeWin32Input {
public:
    using Clock=std::chrono::steady_clock;
    using ReadController=DWORD (WINAPI*)(DWORD,XINPUT_STATE*);

    ClientButtonSample take(bool away=false) { return players_[away].buttons.take(); }

    void key(std::uint8_t mask,bool down,bool away=false) {
        auto& player=players_[away];
        player.set_keyboard(down ? player.keyboard | mask : player.keyboard & ~mask);
    }

    void clear() {
        for(auto& player:players_) {
            player.buttons.clear();
            player.keyboard=player.pad=0;
            player.ignored=player.raw;
        }
    }

    bool poll(ReadController read,bool versus,bool playing,Clock::time_point now,std::optional<bool> assigned_away={}) {
        if(versus!=versus_) {
            versus_=versus;
            next_scan_=now;
            if(!versus)players_.back()={};
        }
        if(!read)return false;

        const auto begin=players_.begin()+(versus && assigned_away.value_or(false) ? 1 : 0);
        const auto end=begin+(versus && !assigned_away.has_value() ? 2 : 1);
        std::array<bool,XUSER_MAX_COUNT> checked{};
        bool pause=false;
        for(auto player=begin;player!=end;++player) {
            if(!player->id)continue;
            XINPUT_STATE state{};
            const auto id=*player->id;
            checked[id]=true;
            if(read(id,&state)==ERROR_SUCCESS)pause |= player->sample(state.Gamepad,playing);
            else player->disconnect();
        }
        // Poll connected pads every frame. Scan for an unassigned device less often.
        if(now>=next_scan_) {
            next_scan_=now+std::chrono::seconds(1);
            for(auto player=begin;player!=end;++player) {
                if(player->id)continue;
                for(DWORD index=0;index<XUSER_MAX_COUNT;++index) {
                    if(checked[index])continue;
                    checked[index]=true;
                    XINPUT_STATE state{};
                    if(read(index,&state)!=ERROR_SUCCESS)continue;
                    player->id=index;
                    player->sample(state.Gamepad,false);
                    break;
                }
            }
        }
        return pause;
    }

private:
    struct Player {
        ClientButtons buttons;
        std::optional<DWORD> id;
        std::uint8_t keyboard=0,pad=0,raw=0,ignored=0,stick=0;
        bool start_down=false;

        void update_buttons(std::uint8_t before) {
            const auto after=keyboard | pad;
            buttons.release(before & ~after);
            buttons.press(after & ~before);
        }

        void set_keyboard(std::uint8_t value) {
            const auto before=keyboard | pad;
            keyboard=value;
            update_buttons(before);
        }

        void disconnect() {
            buttons.cancel(pad & ~keyboard);
            id.reset();
            pad=raw=ignored=stick=0;
            start_down=false;
        }

        bool sample(const XINPUT_GAMEPAD& state,bool playing) {
            const auto before=keyboard | pad;
            stick=axis(state.sThumbLX,2,1) | axis(state.sThumbLY,4,8);
            const auto keys=state.wButtons;
            raw=stick;
            if(keys & XINPUT_GAMEPAD_DPAD_RIGHT)raw |= 1;
            if(keys & XINPUT_GAMEPAD_DPAD_LEFT)raw |= 2;
            if(keys & XINPUT_GAMEPAD_DPAD_DOWN)raw |= 4;
            if(keys & XINPUT_GAMEPAD_DPAD_UP)raw |= 8;
            if(keys & XINPUT_GAMEPAD_B)raw |= 64;
            if(keys & XINPUT_GAMEPAD_A)raw |= 128;
            ignored=playing ? ignored & raw : raw;
            pad=raw & ~ignored;
            update_buttons(before);
            const bool start_pressed=(keys & XINPUT_GAMEPAD_START)!=0;
            const bool pause=start_pressed && !start_down;
            start_down=start_pressed;
            return pause;
        }

        std::uint8_t axis(SHORT value,std::uint8_t negative,std::uint8_t positive) const {
            constexpr int engage=15000,release=9000;
            if(value<=-((stick & negative) ? release : engage))return negative;
            if(value>=((stick & positive) ? release : engage))return positive;
            return 0;
        }
    };

    std::array<Player,2> players_;
    Clock::time_point next_scan_=(Clock::time_point::min)();
    bool versus_=false;
};

}
