#pragma once

#include "captain/practice_run.hpp"
#include <array>
#include <cstddef>
#include <iosfwd>
#include <string_view>
#include <vector>

namespace captain {

class PracticeCapture;
enum class PracticeSeat { home, away };
inline constexpr std::size_t practice_recent_ticks=256;
inline constexpr std::size_t practice_buffered_ticks=8;

std::uint64_t practice_configuration(const PracticeRun&);
std::string practice_peer_checkpoint(const PracticeRun&);

class PracticePeer {
public:
    PracticePeer(const PracticeRun&,PracticeSeat,std::uint64_t tick);

    std::string join_command() const;
    std::string rejoin_command();
    bool ready() const { return stage_==Stage::ready; }
    bool waiting_for_input() const { return stage_==Stage::waiting; }
    std::uint64_t tick() const { return tick_; }

    std::string submit(ClientButtonSample);
    std::string poll_state();
    // Return a follow-up request when the host has committed an input pair.
    std::optional<std::string> accept(PracticeRun&,std::string_view response,PracticeCapture* capture=nullptr,
                                      std::vector<ClientButtonSample> pending={});
    void commit_buffered_input(PracticeRun&,std::string_view,ClientButtonSample,PracticeCapture* capture=nullptr);

private:
    enum class Stage { sync_reply, ready, input_reply, waiting, state_reply, idle_reply, history_reply, recovering };
    using Inputs=std::array<ClientButtonSample,2>;
    struct Recovery {
        PracticeRun run;
        std::uint64_t target;
        std::vector<Inputs> history;
        std::vector<ClientButtonSample> submitted;
    };

    PracticeSeat seat_;
    std::uint64_t configuration_;
    std::uint64_t tick_;
    Stage stage_=Stage::sync_reply;
    std::optional<ClientButtonSample> submitted_;
    bool prior_input_pending_=false;
    std::uint8_t deferred_pressed_=0;
    std::string expected_checkpoint_;
    std::optional<Recovery> recovery_;

    bool batched_history_=true;

    std::size_t recovery_count() const;
    std::string recovery_request() const;
    std::string recover_inputs(PracticeRun&,std::string_view kind,std::uint64_t first,std::istream&,PracticeCapture*);
    void confirm_tick(PracticeRun&,std::uint64_t,Inputs,std::string_view,PracticeCapture*);
    void apply_confirmed_tick(PracticeRun&,std::uint64_t,Inputs,std::string_view,PracticeCapture*);
    void preserve_press(ClientButtonSample committed);
};

}
