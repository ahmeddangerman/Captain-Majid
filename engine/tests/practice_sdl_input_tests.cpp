// Keep the input assertions active in release builds.
#undef NDEBUG

#include "captain/practice_view.hpp"
#include "practice_input_sdl.hpp"
#include "practice_touch_sdl.hpp"
#include <cassert>

using namespace captain;

namespace {
SDL_Event key(Uint32 event_type,SDL_Scancode scancode,bool repeat=false) {
    SDL_Event event{};
    event.type=event_type;
    event.key.keysym.scancode=scancode;
    event.key.repeat=repeat;
    return event;
}

SDL_Event pad_button(Uint32 event_type,SDL_GameControllerButton button,SDL_JoystickID id=7) {
    SDL_Event event{};
    event.type=event_type;
    event.cbutton.which=id;
    event.cbutton.button=button;
    return event;
}

SDL_Event pad_axis(SDL_GameControllerAxis axis,Sint16 value,SDL_JoystickID id=7) {
    SDL_Event event{};
    event.type=SDL_CONTROLLERAXISMOTION;
    event.caxis.which=id;
    event.caxis.axis=axis;
    event.caxis.value=value;
    return event;
}

void check_gamepad() {
    PracticeSdlInput pad;
    const auto push=[&](SDL_GameControllerButton button,SDL_JoystickID id=7) {
        pad.begin_event_batch();
        pad.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,button,id));
        pad.handle(pad_button(SDL_CONTROLLERBUTTONUP,button,id));
        return pad.take();
    };
    assert(push(SDL_CONTROLLER_BUTTON_A).pressed==0);
    pad.select_controller(7);
    assert(push(SDL_CONTROLLER_BUTTON_A,8).pressed==0);
    assert(push(SDL_CONTROLLER_BUTTON_A).pressed==128);
    assert(push(SDL_CONTROLLER_BUTTON_B).pressed==64);

    pad.handle(key(SDL_KEYDOWN,SDL_SCANCODE_RIGHT));
    assert(pad.take().pressed==1);
    pad.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_DPAD_RIGHT));
    pad.handle(key(SDL_KEYUP,SDL_SCANCODE_RIGHT));
    const auto duplicate=pad.take();
    assert(duplicate.held==1 && duplicate.pressed==0);

    pad.handle(pad_axis(SDL_CONTROLLER_AXIS_LEFTX,20000));
    pad.handle(pad_button(SDL_CONTROLLERBUTTONUP,SDL_CONTROLLER_BUTTON_DPAD_RIGHT));
    assert(pad.take().held==1);
    pad.handle(pad_axis(SDL_CONTROLLER_AXIS_LEFTX,12000));
    assert(pad.take().held==1);
    pad.handle(pad_axis(SDL_CONTROLLER_AXIS_LEFTX,5000));
    assert(pad.take().held==0);
    pad.handle(pad_axis(SDL_CONTROLLER_AXIS_LEFTX,-25000));
    pad.handle(pad_axis(SDL_CONTROLLER_AXIS_LEFTY,-25000));
    assert(pad.take().held==10);
    pad.handle(pad_axis(SDL_CONTROLLER_AXIS_LEFTX,25000));
    const auto reversed=pad.take();
    assert(reversed.held==9 && reversed.pressed==1);
    pad.handle(key(SDL_KEYDOWN,SDL_SCANCODE_RIGHT));
    pad.pointer(128);
    pad.take();
    pad.select_controller(std::nullopt);
    const auto disconnected=pad.take();
    assert(disconnected.held==129 && disconnected.pressed==0);
    pad.handle(key(SDL_KEYUP,SDL_SCANCODE_RIGHT));
    pad.pointer(0);

    pad.select_controller(7);
    pad.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_DPAD_RIGHT));
    pad.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_START));
    assert(pad.paused && pad.take().held==0);
    assert(push(SDL_CONTROLLER_BUTTON_A).pressed==0);
    pad.handle(pad_button(SDL_CONTROLLERBUTTONUP,SDL_CONTROLLER_BUTTON_START));
    push(SDL_CONTROLLER_BUTTON_START);
    assert(!pad.paused && pad.take().held==0);
    PracticeSetup setup;
    assert(!setup.tick(push(SDL_CONTROLLER_BUTTON_DPAD_DOWN),false));
    assert(setup.field==PracticeSetupField::duration);
    assert(setup.tick(push(SDL_CONTROLLER_BUTTON_A),false));
    PracticeMatch match(setup.half_seconds,setup.lineup);
    match.tick(push(SDL_CONTROLLER_BUTTON_A));
    assert(match.phase()==PracticePhase::open_play);
    match.tick(push(SDL_CONTROLLER_BUTTON_B));
    assert(match.phase()==PracticePhase::action_menu);

    SDL_Event inactive{};
    inactive.type=SDL_APP_DIDENTERBACKGROUND;
    pad.handle(inactive);
    assert(!pad.active() && pad.paused);
    assert(push(SDL_CONTROLLER_BUTTON_START).pressed==0 && pad.paused);
    inactive.type=SDL_APP_DIDENTERFOREGROUND;
    pad.handle(inactive);
    assert(pad.active() && pad.paused);
    push(SDL_CONTROLLER_BUTTON_START);
    assert(!pad.paused);
}

void check_two_gamepads() {
    PracticeSdlInput input;
    input.local_versus=true;
    input.select_controller(7);
    input.select_controller(8,true);

    input.handle(pad_axis(SDL_CONTROLLER_AXIS_LEFTX,-24000));
    input.handle(pad_axis(SDL_CONTROLLER_AXIS_LEFTX,24000,8));
    input.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_B,8));
    const auto home=input.take();
    const auto away=input.take(true);
    assert(home.held==2 && home.pressed==2);
    assert(away.held==65 && away.pressed==65);

    auto away_right=key(SDL_KEYDOWN,SDL_SCANCODE_D);
    away_right.key.keysym.sym=SDLK_d;
    input.handle(away_right);
    input.select_controller(std::nullopt,true);
    const auto disconnected=input.take(true);
    assert(disconnected.held==1 && disconnected.pressed==0);
    assert(input.take().held==2);
    input.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_A,8));
    assert(input.take(true).pressed==0);

    input.select_controller(9,true);
    input.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_A,9));
    assert(input.take(true).pressed==128);
    assert(input.take().held==2);
    SDL_Event new_layout{};
    new_layout.type=SDL_KEYMAPCHANGED;
    input.handle(new_layout);
    assert(input.take(true).held==128);
    input.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_START));
    input.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_START,9));
    assert(input.paused && input.take().held==0 && input.take(true).held==0);
    input.handle(pad_button(SDL_CONTROLLERBUTTONUP,SDL_CONTROLLER_BUTTON_START,9));
    input.begin_event_batch();
    input.handle(pad_button(SDL_CONTROLLERBUTTONDOWN,SDL_CONTROLLER_BUTTON_START,9));
    assert(!input.paused);
}

void check_touch() {
    PracticeSdlTouch touch(1152,600);
    PracticeSdlInput input;
    const auto send=[&](Uint32 type,unsigned control,SDL_FingerID id,SDL_TouchID device=1) {
        const auto area=touch.controls()[control].area;
        SDL_Event event{};
        event.type=type;
        event.tfinger.touchId=device;
        event.tfinger.fingerId=id;
        event.tfinger.x=(area.x+area.w/2)/1152.0f;
        event.tfinger.y=(area.y+area.h/2)/756.0f;
        assert(touch.handle(event,false));
        input.pointer(touch.held());
        return input.take();
    };
    assert(send(SDL_FINGERDOWN,0,12).pressed==1);
    assert(send(SDL_FINGERDOWN,5,13).held==129);
    assert(send(SDL_FINGERUP,5,13).held==1);
    const auto slide=send(SDL_FINGERMOTION,3,12);
    assert(slide.held==8 && slide.pressed==8);
    assert(send(SDL_FINGERDOWN,3,12,2).pressed==0);
    assert(send(SDL_FINGERUP,3,12).held==8);
    assert(send(SDL_FINGERUP,3,12,2).held==0);
    assert(send(SDL_FINGERDOWN,4,15).pressed==64);
    assert(send(SDL_FINGERMOTION,5,15).held==64);
    assert(send(SDL_FINGERUP,5,15).held==0);
    assert(send(SDL_FINGERMOTION,3,16).pressed==0);

    const auto confirm=touch.controls()[5].area;
    SDL_Event mouse{};
    mouse.type=SDL_MOUSEBUTTONDOWN;
    mouse.button.button=SDL_BUTTON_LEFT;
    mouse.button.x=confirm.x+1;
    mouse.button.y=confirm.y+1;
    mouse.button.which=SDL_TOUCH_MOUSEID;
    assert(!touch.handle(mouse,false) && touch.held()==0);
    mouse.button.which=0;
    assert(touch.handle(mouse,false) && touch.held()==128);
    SDL_Event leave{};
    leave.type=SDL_WINDOWEVENT;
    leave.window.event=SDL_WINDOWEVENT_LEAVE;
    assert(touch.handle(leave,false));
    assert(touch.held()==0);
    const auto pause=touch.controls()[6].area;
    mouse.button.x=pause.x+1;
    mouse.button.y=pause.y+1;
    assert(touch.handle(mouse,true) && touch.held()==0);
    assert(touch.handle(mouse,false) && touch.held()==PracticeSdlTouch::pause);
}
}

int main() {
    check_gamepad();
    check_two_gamepads();
    check_touch();
    auto german_z=key(SDL_KEYDOWN,SDL_SCANCODE_Y);
    german_z.key.keysym.sym=SDLK_z;
    auto german_y=key(SDL_KEYDOWN,SDL_SCANCODE_Z);
    german_y.key.keysym.sym=SDLK_y;
    PracticeSdlInput german_input;
    german_input.handle(german_y);
    assert(german_input.take().pressed==0);
    german_input.handle(german_z);
    assert(german_input.take().pressed==128);

    PracticeSdlInput versus_input;
    versus_input.local_versus=true;
    auto away_action=key(SDL_KEYDOWN,SDL_SCANCODE_F);
    away_action.key.keysym.sym=SDLK_f;
    versus_input.handle(away_action);
    assert(versus_input.take().pressed==0);
    assert(versus_input.take(true).pressed==64);
    versus_input.toggle_pause();
    assert(versus_input.take(true).held==0);
    versus_input.toggle_pause();
    auto non_latin_confirm=key(SDL_KEYDOWN,SDL_SCANCODE_G);
    non_latin_confirm.key.keysym.sym=0x644;
    versus_input.handle(non_latin_confirm);
    assert(versus_input.take(true).pressed==128);
    assert(versus_input.take().pressed==0);

    PracticeSetup setup;
    setup.lineup=3;
    setup.half_seconds=5;
    PracticeSdlInput input;
    for(const auto expected:{PracticeSetupField::duration,PracticeSetupField::challenge,
                             PracticeSetupField::rules,PracticeSetupField::lineup}) {
        input.handle(key(SDL_KEYDOWN,SDL_SCANCODE_DOWN));
        input.handle(key(SDL_KEYUP,SDL_SCANCODE_DOWN));
        assert(!setup.tick(input.take(),false) && setup.field==expected);
    }
    input.handle(key(SDL_KEYDOWN,SDL_SCANCODE_Z));
    assert(setup.tick(input.take(),false));
    input.clear();
    PracticeMatch match(setup.half_seconds,setup.lineup);
    const auto tick=[&]{if(!input.paused)match.tick(input.take());};
    const auto press=[&](SDL_Scancode scancode) {
        input.handle(key(SDL_KEYDOWN,scancode));
        input.handle(key(SDL_KEYUP,scancode));
        tick();
    };
    input.handle(key(SDL_KEYDOWN,SDL_SCANCODE_Z,true));
    tick();
    assert(match.phase()==PracticePhase::kickoff);
    input.handle(key(SDL_KEYUP,SDL_SCANCODE_Z));
    press(SDL_SCANCODE_Z);
    assert(match.phase()==PracticePhase::open_play);
    const auto starting_state=match.checkpoint();
    input.handle(key(SDL_KEYDOWN,SDL_SCANCODE_DOWN));
    SDL_Event focus{};
    focus.type=SDL_WINDOWEVENT;
    focus.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
    input.handle(focus);
    tick();
    assert(input.paused && match.checkpoint()==starting_state);
    input.handle(key(SDL_KEYDOWN,SDL_SCANCODE_SPACE,true));
    assert(input.paused);
    press(SDL_SCANCODE_SPACE);
    assert(input.paused && !input.active());
    focus.window.event=SDL_WINDOWEVENT_FOCUS_GAINED;
    input.handle(focus);
    press(SDL_SCANCODE_SPACE);
    assert(!input.paused && match.players()[0].y==48);

    press(SDL_SCANCODE_X);
    press(SDL_SCANCODE_Z);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_Z);
    for(int step=0;step<12 && match.phase()==PracticePhase::flight;++step)tick();
    assert(match.phase()==PracticePhase::open_play && match.owner()==2);
    press(SDL_SCANCODE_X);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_Z);
    for(int step=0;step<12 && match.phase()==PracticePhase::flight;++step)tick();
    assert(match.phase()==PracticePhase::kickoff && match.score()[0]==1 && !match.home_kickoff());

    const auto defend_half=[&] {
        press(SDL_SCANCODE_Z);
        press(SDL_SCANCODE_UP);
        for(int step=0;step<8 && !match.can_tackle();++step)press(SDL_SCANCODE_RIGHT);
        assert(match.can_tackle());
        press(SDL_SCANCODE_X);
        assert(match.notice()==PracticeNotice::tackle && match.owner()==0);
        press(SDL_SCANCODE_X);
        assert(match.phase()==PracticePhase::action_menu);
        press(SDL_SCANCODE_Z);
        press(SDL_SCANCODE_Z);
        for(int step=0;step<12 && match.phase()==PracticePhase::flight;++step)tick();
        assert(match.phase()==PracticePhase::open_play && match.owner()==1);
        input.handle(key(SDL_KEYDOWN,SDL_SCANCODE_LEFT));
        for(int step=0;step<100 && match.phase()==PracticePhase::open_play;++step)tick();
        input.handle(key(SDL_KEYUP,SDL_SCANCODE_LEFT));
    };
    defend_half();
    assert(match.phase()==PracticePhase::halftime && match.score()[0]==1);
    press(SDL_SCANCODE_Z);
    assert(match.half()==2 && !match.home_kickoff());
    defend_half();
    assert(match.result()==PracticeResult::home_win);
    press(SDL_SCANCODE_Z);
    assert(match.half()==1 && match.home_kickoff() && match.score()[0]==0);
    input.handle(key(SDL_KEYDOWN,SDL_SCANCODE_ESCAPE));
    assert(!input.running);
}
