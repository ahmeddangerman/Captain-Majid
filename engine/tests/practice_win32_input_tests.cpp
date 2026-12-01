#undef NDEBUG
#include "practice_input_win32.hpp"
#include <cassert>

using namespace captain;

namespace {
std::array<std::optional<XINPUT_GAMEPAD>,XUSER_MAX_COUNT> pads;

DWORD WINAPI read_pad(DWORD index,XINPUT_STATE* state) {
    if(!pads.at(index))return ERROR_DEVICE_NOT_CONNECTED;
    state->Gamepad=*pads[index];
    return ERROR_SUCCESS;
}
}

int main() {
    PracticeWin32Input input;
    const auto start=PracticeWin32Input::Clock::now();
    const auto poll=[&](unsigned elapsed,bool versus=true,bool playing=true) {
        return input.poll(read_pad,versus,playing,start+std::chrono::milliseconds(elapsed));
    };
    pads[1].emplace();
    pads[3].emplace();
    pads[1]->wButtons=XINPUT_GAMEPAD_A;
    assert(!poll(0));
    assert(input.take().pressed==0);
    pads[1]->wButtons=0;
    assert(!poll(16));
    pads[1]->wButtons=XINPUT_GAMEPAD_A;
    pads[1]->sThumbLY=25000;
    pads[3]->sThumbLX=-25000;
    pads[3]->wButtons=XINPUT_GAMEPAD_B;
    assert(!poll(32));
    const auto home=input.take();
    const auto away=input.take(true);
    assert(home.held==136 && home.pressed==136);
    assert(away.held==66 && away.pressed==66);

    input.key(8,true);
    pads[1]->sThumbLY=12000;
    assert(!poll(48));
    assert(input.take().held==136);
    pads[1].reset();
    assert(!poll(64));
    assert(input.take().held==8);
    assert(input.take(true).held==66);
    input.key(8,false);
    assert(input.take().held==0);

    pads[0].emplace();
    pads[0]->wButtons=XINPUT_GAMEPAD_START;
    assert(!poll(1024));
    pads[0]->wButtons=XINPUT_GAMEPAD_DPAD_RIGHT;
    assert(!poll(1040));
    assert(input.take().held==1 && input.take(true).held==66);
    input.clear();
    assert(!poll(1056));
    assert(input.take().held==0 && input.take(true).held==0);
    pads[3]->wButtons=XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_A;
    assert(poll(1072,true,false));
    assert(!poll(1088));
    assert(input.take(true).held==0);
    pads[3]->wButtons=0;
    assert(!poll(1104));
    pads[3]->wButtons=XINPUT_GAMEPAD_A;
    assert(!poll(1120));
    assert(input.take(true).pressed==128);
    assert(!poll(1136,false));
    assert(input.take(true).held==0);

    pads.fill(std::nullopt);
    pads[2].emplace();
    PracticeWin32Input away_window;
    assert(!away_window.poll(read_pad,true,true,start,true));
    pads[2]->wButtons=XINPUT_GAMEPAD_A;
    assert(!away_window.poll(read_pad,true,true,start+std::chrono::milliseconds(16),true));
    assert(away_window.take().pressed==0);
    assert(away_window.take(true).pressed==128);
}
