#pragma once
#include "captain/match_runtime.hpp"

namespace captain {
struct ClientButtonSample { std::uint8_t held=0,pressed=0; };
class ClientButtons {
public:
 void press(std::uint8_t mask);
 void release(std::uint8_t mask);
 void cancel(std::uint8_t mask);
 void clear();
 ClientButtonSample take();
 ClientButtonSample take(const MatchRuntimeState& state);
private:
 std::uint8_t held_=0,pressed_=0;
 std::uint8_t pending_direction_=0;
 std::optional<std::uint8_t> movement_player_{};
 std::uint8_t movement_side_=0;
};
std::optional<std::uint8_t> open_play_player(const MatchRuntimeState& state);
// Chooses only an input or a presentation acknowledgement; it never supplies an outcome.
bool is_placeholder_presentation_pending(FieldSessionPhase);
MatchInput client_input(const MatchRuntimeState&,std::uint8_t held,std::uint8_t pressed,bool acknowledge_placeholder=false);
}
