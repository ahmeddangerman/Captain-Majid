#pragma once
#include <cstdint>

namespace captain {
enum class ClassicResultRoute : std::uint8_t {
    home_win_scene,loss_scene,replay_after_draw,advance_after_draw
};
}
