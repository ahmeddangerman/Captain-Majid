#pragma once
#include "captain/phase_session.hpp"
#include "captain/shot_content.hpp"
namespace captain {
// Physical keeper decisions may retain bit128 from their strength roll.
bool is_supported_session_keeper_choice(std::uint8_t shot_side,std::uint8_t action,std::uint8_t subtype) noexcept;
// Phase validation for a keeper attempt reached from the opponent area-shot loop.
bool is_general_keeper_session_state(const PhaseSessionState& state) noexcept;
void validate_general_keeper_session_state(const PhaseSessionState& state);
// Preserve the historical sampled phases while using the normal comparison.
PhaseSessionState compare_sampled_home_goalkeeper(const PhaseSessionState& input,const ShotContent& content);
// Prepared DD1C dispatch through normal8509 or stunned8900, before presentation.
PhaseSessionState prepare_session_keeper_entry(const PhaseSessionState& input);
// Original8900..8917: explicit descending thresholds, final threshold zero.
PhaseSessionState resolve_session_stunned_keeper(const PhaseSessionState& input,
 const std::array<std::uint8_t,2>& thresholds);
// Prefer the owning immutable provider; an explicit old observation must agree.
PhaseSessionState resolve_session_stunned_keeper(const PhaseSessionState& input,
 const ShotContent& content,std::optional<std::array<std::uint8_t,2>> observed={});
// Prepared at $852F after explicit acknowledgement of the keeper chooser.
// Human action2 and away scalar specials require their explicit typed provider.
PhaseSessionState resolve_prepared_session_keeper(const PhaseSessionState& input,
 std::uint8_t action,std::uint8_t subtype,std::uint8_t opponent_team,
 const ShotContent& content);
// Resolve ordinary away AI choice and comparison using the supplied RNG bytes.
PhaseSessionState resolve_session_ai_keeper(const PhaseSessionState& input,const ShotContent& content);
}
