#pragma once
#include "captain/match_runtime.hpp"
#include "captain/classic_localization.hpp"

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
struct MatchActionMenuView {
 std::array<std::uint8_t,4> directions{};
 ClassicActionMenuKind kind=ClassicActionMenuKind::attack;
};
// Choose the current human panel's owning direction namespace for both hosts.
// Missing provider data leaves the panel unavailable, without an alias fallback.
std::optional<MatchActionMenuView> match_action_menu_view(const PhaseSessionState&,const ShotContent&);
// Chooses only an input or a presentation acknowledgement; it never supplies an outcome.
bool is_placeholder_presentation_pending(FieldSessionPhase);
bool is_placeholder_presentation_pending(const PhaseSessionState&);
MatchInput client_input(const MatchRuntimeState&,std::uint8_t held,std::uint8_t pressed,bool acknowledge_placeholder=false);
// Native hosts keep the result panel visible until a fresh confirm press.
// A committed campaign ending has no further automatic gameplay operation.
bool classic_host_can_step(const PhaseSessionState&,std::uint8_t pressed) noexcept;
}
