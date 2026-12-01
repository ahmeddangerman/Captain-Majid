#pragma once

#include "captain/practice_peer.hpp"
#include <chrono>
#include <deque>
#include <memory>
#include <string_view>

namespace captain {

struct PracticeLoopbackOptions {
    std::uint16_t port;
    PracticeSeat seat;
    std::uint32_t address=0x7f000001u;
    bool buffered=false;
};

// Returns the address in host byte order.
std::uint32_t parse_practice_host(std::string_view);

class PracticeLoopback {
public:
    using Clock=std::chrono::steady_clock;

    PracticeLoopback(const PracticeRun&,PracticeLoopbackOptions,std::uint64_t tick);
    ~PracticeLoopback();

    bool ready() const;
    bool waiting_for_player() const { return waiting_; }
    bool disconnected() const { return !first_connection_ && !socket_; }
    std::string_view connection_error() const { return connection_error_; }
    bool reconnect();
    bool submit(ClientButtonSample);
    // Poll without blocking. Return true when the match or its waiting notice changes.
    bool update(PracticeRun&,PracticeCapture*,Clock::time_point now);

private:
    static constexpr std::size_t minimum_buffered_ticks=2;

    struct Socket;
    struct BufferedInput {
        ClientButtonSample buttons;
        Clock::time_point sampled_at;
    };
    PracticeLoopbackOptions options_;
    PracticePeer peer_;
    std::unique_ptr<Socket> socket_;
    std::string outgoing_;
    std::string incoming_;
    std::string legacy_submission_;
    bool combined_inputs_=true;
    std::deque<BufferedInput> buffered_inputs_;
    std::size_t sent_inputs_=0;
    std::size_t buffered_limit_=minimum_buffered_ticks;
    bool confirmed_buffered_input_=false;
    Clock::time_point next_poll_{};
    std::optional<Clock::time_point> reconnect_deadline_;
    std::optional<Clock::time_point> request_started_;
    std::optional<Clock::time_point> submitted_at_;
    bool first_connection_=true;
    bool waiting_=false;
    std::string connection_error_;

    void open_socket();
    void disconnect(const char* error);
    void send_join(bool reconnecting);
    void send_request(std::string);
    void send_buffered_inputs(Clock::time_point);
    void measure_buffered_delay(Clock::time_point sent,Clock::time_point received);
    void accept_buffered_reply(PracticeRun&,PracticeCapture*,std::string_view,Clock::time_point);
    bool update_connected(PracticeRun&,PracticeCapture*,Clock::time_point);
};

}
