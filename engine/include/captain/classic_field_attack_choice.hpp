#pragma once
#include "captain/phase_session.hpp"
#include "captain/shot_content.hpp"

namespace captain {
// The common875D/87C7 final action law. This value owns no session phase,
// route, energy, attack preparation, presentation, clock or RNG advancement.
// random_first is the actual returned byte, including recipient retry shifts.
// A missing target means no target writer; it is not a physical zero store.
struct ClassicFieldAttackChoice {
    std::uint8_t action=0,raw_subtype=0,random_first=0;
    std::optional<std::uint8_t> recipient{},cell{},story_candidate{};
};
// Applies the one-shot Bank 28 $8860 (candidate 7) / $88A8 (candidate 8) story
// flags and alternate profile writes, returning script 21 or 22 on first trigger.
std::optional<std::uint8_t> apply_classic_field_ai_story_prelude(PhaseSessionState&,std::optional<std::uint8_t>);
// Requires a valid unchanged input snapshot and the field (+4) provider.
// Ordered special catalogs are queried on that snapshot with its actual route.
// Generic, named and flag-selected effective types retain their existing
// provider limits; this function does not substitute goal-area (+5) data.
ClassicFieldAttackChoice choose_classic_field_attack(const PhaseSessionState&,const ShotContent&);
}
