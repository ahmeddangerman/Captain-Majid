#pragma once

#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/playback_control.hpp"
#include <filesystem>

namespace captain {

class ClassicMatchPlayback {
public:
    static constexpr unsigned ticks_per_second=20;
    ClassicMatchPlayback(const std::filesystem::path& directory, const MatchContent& content,
                         const MatchContentIdentity& identity);

    const MatchRuntimeState& state() const { return state_; }
    std::uint64_t last_sequence() const { return checkpoints_.front().last_sequence+inputs_.size(); }
    bool playing() const { return playing_; }
    bool legacy_recorded_rules() const { return legacy_recorded_rules_; }
    std::optional<PassOutcome> pass_outcome() const;
    void pause() { playing_=false; }
    void seek(std::uint64_t sequence);
    void advance(unsigned ticks);
    void control(PlaybackControl);

private:
    static constexpr std::size_t checkpoint_interval=100;
    struct PassNotice {
        std::size_t tick;
        PassOutcome outcome;
    };
    std::optional<PassOutcome> step(ClientButtonSample);
    void move_to(std::size_t tick);

    const MatchContent& content_;
    MatchRuntimeState state_;
    std::vector<ClientButtonSample> inputs_;
    std::vector<MatchRuntimeState> checkpoints_;
    std::vector<PassNotice> passes_;
    std::vector<std::size_t> match_events_;
    std::size_t tick_=0;
    bool playing_=false;
    bool legacy_recorded_rules_=false;
};

}
