#pragma once

#include <SDL_events.h>
#include <SDL_rect.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace captain {

struct PracticeTouchControl {
    std::uint8_t mask;
    SDL_Rect area;
};

class PracticeSdlTouch {
public:
    static constexpr std::uint8_t pause=16;
    static constexpr int bar_height=156;

    PracticeSdlTouch(int width,int top):width_(width),height_(top+bar_height),
        controls_{{
            {1,{128,top+56,46,46}}, {2,{32,top+56,46,46}},
            {4,{80,top+104,46,46}}, {8,{80,top+8,46,46}},
            {64,{width-230,top+54,88,74}}, {128,{width-126,top+32,94,80}},
            {pause,{width/2-36,top+57,72,45}}
        }} {}

    const std::array<PracticeTouchControl,7>& controls() const { return controls_; }
    int height() const { return height_; }

    static bool available(std::uint8_t mask,bool setup) { return !setup || (mask!=pause && mask!=64); }

    std::uint8_t held() const {
        std::uint8_t mask=0;
        for(const auto& contact:contacts_)mask |= contact.mask;
        return mask;
    }

    void clear() { contacts_.clear(); }

    bool handle(const SDL_Event& event,bool setup) {
        switch(event.type) {
        case SDL_FINGERDOWN:
        case SDL_FINGERUP:
        case SDL_FINGERMOTION:
            if(event.tfinger.touchId==SDL_MOUSE_TOUCHID)return false;
            apply(event.tfinger.touchId,event.tfinger.fingerId,touch_point(event.tfinger.x,event.tfinger.y),
                  event.type==SDL_FINGERDOWN,event.type==SDL_FINGERUP,setup);
            return true;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if(event.button.which==SDL_TOUCH_MOUSEID || event.button.button!=SDL_BUTTON_LEFT)return false;
            apply(SDL_MOUSE_TOUCHID,0,{event.button.x,event.button.y},
                  event.type==SDL_MOUSEBUTTONDOWN,event.type==SDL_MOUSEBUTTONUP,setup);
            return true;
        case SDL_MOUSEMOTION:
            if(event.motion.which==SDL_TOUCH_MOUSEID)return false;
            apply(SDL_MOUSE_TOUCHID,0,{event.motion.x,event.motion.y},false,!(event.motion.state & SDL_BUTTON_LMASK),setup);
            return true;
        case SDL_WINDOWEVENT:
            if(event.window.event!=SDL_WINDOWEVENT_LEAVE)return false;
            apply(SDL_MOUSE_TOUCHID,0,{},false,true,setup);
            return true;
        default:
            return false;
        }
    }

private:
    struct Contact {
        SDL_TouchID device;
        SDL_FingerID finger;
        std::uint8_t mask;
        bool directional;
    };

    int width_,height_;
    std::array<PracticeTouchControl,7> controls_;
    std::vector<Contact> contacts_;

    SDL_Point touch_point(float x,float y) const {
        // SDL adjusts both pointer types for the renderer's logical viewport.
        // Finger coordinates are still normalized after that adjustment.
        if(!(x>=0 && x<=1 && y>=0 && y<=1))return {-1,-1};
        return {static_cast<int>(x*width_),static_cast<int>(y*height_)};
    }

    std::uint8_t mask_at(SDL_Point point,bool setup) const {
        for(const auto& control:controls_)
            if(available(control.mask,setup) && SDL_PointInRect(&point,&control.area))return control.mask;
        return 0;
    }

    void apply(SDL_TouchID device,SDL_FingerID finger,SDL_Point point,bool down,bool up,bool setup) {
        const auto existing=std::find_if(contacts_.begin(),contacts_.end(),[&](const Contact& contact) {
            return contact.device==device && contact.finger==finger;
        });
        if(up) {
            if(existing!=contacts_.end())contacts_.erase(existing);
            return;
        }
        if(down) {
            const auto mask=mask_at(point,setup);
            if(mask && existing==contacts_.end())contacts_.push_back({device,finger,mask,(mask & 15)!=0});
            return;
        }
        if(existing!=contacts_.end() && existing->directional)existing->mask=mask_at(point,setup) & 15;
    }
};

}
