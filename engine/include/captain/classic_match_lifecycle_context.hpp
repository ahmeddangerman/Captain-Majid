#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace captain {
enum class ClassicMatchLifecycleStage : std::uint8_t {
    opening_kickoff,timed_match,interval,penalties,result_pending,ending
};
// Immutable provenance of a consumed dispatcher operation. These historical
// source bytes are not another independently advanced score or fixture.
struct ClassicPeriodDispatchContext {
    std::uint8_t finished_period27=0,stage26=0,opponent2b=0,opening44f=0;
    std::array<std::uint8_t,2> goals{};
};
struct ClassicMatchLifecycleContext {
    ClassicMatchLifecycleStage stage=ClassicMatchLifecycleStage::timed_match;
    std::optional<std::uint8_t> period27{},opening44f{},opponent2b{};
    std::optional<ClassicPeriodDispatchContext> dispatch{};
};
}
