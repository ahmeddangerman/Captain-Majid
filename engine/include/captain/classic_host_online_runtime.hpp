#pragma once

#include "captain/classic_localization.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace captain {

enum class ClassicHostOnlineRuntimeMode : std::uint8_t {
    off = 0,
    direct_host = 1,
    direct_join = 2,
    relay_create = 3,
    relay_join = 4
};

struct ClassicHostOnlineRuntimeConfig {
    ClassicHostOnlineRuntimeMode mode = ClassicHostOnlineRuntimeMode::off;
    bool host_set = false;
    bool join_set = false;
    bool relay_set = false;
    std::uint16_t host_port = 0u;
    std::string join_host;
    std::uint16_t join_port = 0u;
    std::string relay_host;
    std::uint16_t relay_port = 0u;
    std::string room_code;
    int seat = -1;
    std::string transcript_path;
    std::uint8_t stage_id = 1u;
    bool rebirth_fx = false;
    std::uint32_t rng_seed = 0u;

    bool enabled() const noexcept { return mode != ClassicHostOnlineRuntimeMode::off; }
};

struct ClassicHostOnlineRuntimeHud {
    bool visible = false;
    bool right_to_left = false;
    ClassicUiSide badge_side = ClassicUiSide::left;
    bool desynced = false;
    std::wstring compact_line;
};

bool classic_host_online_runtime_consume_arg(ClassicHostOnlineRuntimeConfig& cfg, int argc,
                                             const char* const* argv, int& index, bool& consumed,
                                             std::string& error);
bool classic_host_online_runtime_consume_arg_wide(ClassicHostOnlineRuntimeConfig& cfg, int argc,
                                                  const wchar_t* const* argv, int& index,
                                                  bool& consumed, std::string& error);
bool classic_host_online_runtime_finalize(ClassicHostOnlineRuntimeConfig& cfg, std::string& error);
std::string run_classic_host_online_runtime_self_check_json();

class ClassicHostOnlineRuntime {
public:
    ClassicHostOnlineRuntime();
    ~ClassicHostOnlineRuntime();
    ClassicHostOnlineRuntime(const ClassicHostOnlineRuntime&) = delete;
    ClassicHostOnlineRuntime& operator=(const ClassicHostOnlineRuntime&) = delete;
    ClassicHostOnlineRuntime(ClassicHostOnlineRuntime&&) noexcept;
    ClassicHostOnlineRuntime& operator=(ClassicHostOnlineRuntime&&) noexcept;

    bool start(const ClassicHostOnlineRuntimeConfig& cfg, std::string& error);
    void pump(std::uint8_t local_held, std::uint8_t local_pressed);
    ClassicHostOnlineRuntimeHud hud(ClassicLanguage lang) const;
    bool active() const noexcept;
    std::string room_code() const;
    std::uint16_t bound_port() const noexcept;
    void stop() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace captain
