#include "captain/classic_host_online_runtime.hpp"

#include "classic_host_online.hpp"

#include <chrono>
#include <cstdio>
#include <thread>
#include <utility>

namespace captain {
namespace {

using namespace captain::host_online;

ClassicHostOnlineConfig to_internal_config(const ClassicHostOnlineRuntimeConfig& src) {
    ClassicHostOnlineConfig dst{};
    dst.host_set = src.host_set;
    dst.join_set = src.join_set;
    dst.relay_set = src.relay_set;
    dst.host_port = src.host_port;
    dst.join_host = src.join_host;
    dst.join_port = src.join_port;
    dst.relay_host = src.relay_host;
    dst.relay_port = src.relay_port;
    dst.room_code = src.room_code;
    dst.seat = src.seat;
    dst.transcript_path = src.transcript_path;
    switch (src.mode) {
        case ClassicHostOnlineRuntimeMode::direct_host: dst.mode = ClassicHostOnlineMode::direct_host; break;
        case ClassicHostOnlineRuntimeMode::direct_join: dst.mode = ClassicHostOnlineMode::direct_join; break;
        case ClassicHostOnlineRuntimeMode::relay_create: dst.mode = ClassicHostOnlineMode::relay_create; break;
        case ClassicHostOnlineRuntimeMode::relay_join: dst.mode = ClassicHostOnlineMode::relay_join; break;
        case ClassicHostOnlineRuntimeMode::off:
        default: dst.mode = ClassicHostOnlineMode::off; break;
    }
    return dst;
}

void copy_from_internal_config(const ClassicHostOnlineConfig& src, ClassicHostOnlineRuntimeConfig& dst) {
    dst.host_set = src.host_set;
    dst.join_set = src.join_set;
    dst.relay_set = src.relay_set;
    dst.host_port = src.host_port;
    dst.join_host = src.join_host;
    dst.join_port = src.join_port;
    dst.relay_host = src.relay_host;
    dst.relay_port = src.relay_port;
    dst.room_code = src.room_code;
    dst.seat = src.seat;
    dst.transcript_path = src.transcript_path;
    switch (src.mode) {
        case ClassicHostOnlineMode::direct_host: dst.mode = ClassicHostOnlineRuntimeMode::direct_host; break;
        case ClassicHostOnlineMode::direct_join: dst.mode = ClassicHostOnlineRuntimeMode::direct_join; break;
        case ClassicHostOnlineMode::relay_create: dst.mode = ClassicHostOnlineRuntimeMode::relay_create; break;
        case ClassicHostOnlineMode::relay_join: dst.mode = ClassicHostOnlineRuntimeMode::relay_join; break;
        case ClassicHostOnlineMode::off:
        default: dst.mode = ClassicHostOnlineRuntimeMode::off; break;
    }
}

template <typename CharT>
bool consume_arg_impl(ClassicHostOnlineRuntimeConfig& cfg, int argc, const CharT* const* argv,
                      int& index, bool& consumed, std::string& error) {
    consumed = false;
    ClassicHostOnlineConfig tmp = to_internal_config(cfg);
    const ClassicHostOnlineArgStatus st = classic_host_online_consume_arg(tmp, argc, argv, index, error);
    if (st == ClassicHostOnlineArgStatus::error) {
        return false;
    }
    if (st == ClassicHostOnlineArgStatus::consumed) {
        copy_from_internal_config(tmp, cfg);
        consumed = true;
    }
    return true;
}

} // namespace

bool classic_host_online_runtime_consume_arg(ClassicHostOnlineRuntimeConfig& cfg, int argc,
                                             const char* const* argv, int& index, bool& consumed,
                                             std::string& error) {
    return consume_arg_impl(cfg, argc, argv, index, consumed, error);
}

bool classic_host_online_runtime_consume_arg_wide(ClassicHostOnlineRuntimeConfig& cfg, int argc,
                                                  const wchar_t* const* argv, int& index,
                                                  bool& consumed, std::string& error) {
    return consume_arg_impl(cfg, argc, argv, index, consumed, error);
}

bool classic_host_online_runtime_finalize(ClassicHostOnlineRuntimeConfig& cfg, std::string& error) {
    ClassicHostOnlineConfig tmp = to_internal_config(cfg);
    const bool ok = classic_host_online_finalize(tmp, error);
    copy_from_internal_config(tmp, cfg);
    return ok;
}

std::string run_classic_host_online_runtime_self_check_json() {
    auto host = std::make_unique<ClassicHostOnlineSession>();
    auto guest = std::make_unique<ClassicHostOnlineSession>();
    if (!host->bind(0u) || !guest->bind(0u)) {
        return "{\"schema\":\"captain.classic.online_self_check.v1\",\"ok\":false,\"reason\":\"bind_failed\"}";
    }
    OnlineRoomConfig rc{};
    rc.mode = OnlineMatchMode::classic_original;
    rc.participant_cap = 2u;
    rc.spectator_cap = 0u;
    rc.redundant_window = 4u;
    rc.checksum_interval_frames = 8u;
    rc.stage_id = 1u;
    if (!host->host_open_room(rc, 0x1001ULL, "Host")) {
        return "{\"schema\":\"captain.classic.online_self_check.v1\",\"ok\":false,\"reason\":\"open_room_failed\"}";
    }
    if (!guest->send_join_request(host->local_endpoint(), host->room_code(), 0x2002ULL, "Guest",
                                  OnlineSeat::unassigned, rc.mode, rc.ruleset_crc32)) {
        return "{\"schema\":\"captain.classic.online_self_check.v1\",\"ok\":false,\"reason\":\"join_send_failed\"}";
    }
    bool accepted = false;
    OnlineRelayJoinResponse reply{};
    for (int i = 0; i < 64 && !accepted; ++i) {
        (void)host->host_serve_joins();
        if (guest->poll_lobby_reply(reply) && reply.accepted) {
            accepted = true;
            break;
        }
        std::this_thread::yield();
    }
    if (!accepted || !host->room_full()) {
        return "{\"schema\":\"captain.classic.online_self_check.v1\",\"ok\":false,\"reason\":\"lobby_timeout\"}";
    }
    ClassicHostOnlineMatchSetup hs = host->host_setup();
    hs.rng_seed = 0xCAFEBABEu;
    ClassicHostOnlineMatchSetup gs = ClassicHostOnlineSession::setup_from_reply(reply, 2u);
    gs.peers[static_cast<std::size_t>(OnlineSeat::host)] = host->local_endpoint();
    gs.rng_seed = 0xCAFEBABEu;
    if (!host->begin_match(hs) || !guest->begin_match(gs)) {
        return "{\"schema\":\"captain.classic.online_self_check.v1\",\"ok\":false,\"reason\":\"begin_failed\"}";
    }

    ClassicOnlineBridgeStepResult hres{};
    ClassicOnlineBridgeStepResult gres{};
    constexpr std::uint32_t kTargetFrames = 16u;
    for (int step = 0; step < 256 && (host->confirmed_frame() < kTargetFrames || guest->confirmed_frame() < kTargetFrames);
         ++step) {
        const std::uint8_t hb = static_cast<std::uint8_t>((step & 1) ? kButtonRight : kButtonA);
        const std::uint8_t gb = static_cast<std::uint8_t>((step & 1) ? kButtonLeft : kButtonB);
        if (host->speculative_frame() < kTargetFrames) {
            (void)host->tick(hb, 0u, hres);
        } else {
            host->pump(hres);
        }
        if (guest->speculative_frame() < kTargetFrames) {
            (void)guest->tick(gb, 0u, gres);
        } else {
            guest->pump(gres);
        }
        if ((step & 7) == 7) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } else {
            std::this_thread::yield();
        }
    }

    const bool frames_ok = host->sim_frame() >= kTargetFrames && guest->sim_frame() >= kTargetFrames &&
                           !host->desync_detected() && !guest->desync_detected();
    const bool checksum_ok = frames_ok && host->checksum() == guest->checksum();
    const auto hud_en = classic_host_online_hud_view(*host, ClassicLanguage::english);
    const auto hud_ar = classic_host_online_hud_view(*host, ClassicLanguage::arabic);
    const auto hud_ja = classic_host_online_hud_view(*host, ClassicLanguage::japanese);
    const bool hud_ok = hud_en.visible && !hud_en.compact_line.empty() && hud_ar.right_to_left &&
                        !hud_ar.compact_line.empty() && !hud_ja.compact_line.empty();
    const bool ok = checksum_ok && hud_ok;

    host->close();
    guest->close();

    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "{\"schema\":\"captain.classic.online_self_check.v1\",\"ok\":%s,"
                  "\"host_frames\":%u,\"guest_frames\":%u,\"checksum_match\":%s,\"trilingual_hud_ok\":%s}",
                  ok ? "true" : "false", static_cast<unsigned>(host->sim_frame()),
                  static_cast<unsigned>(guest->sim_frame()), checksum_ok ? "true" : "false",
                  hud_ok ? "true" : "false");
    return std::string(buf);
}

struct ClassicHostOnlineRuntime::Impl {
    std::unique_ptr<ClassicHostOnlineSession> session = std::make_unique<ClassicHostOnlineSession>();
    ClassicHostOnlineRuntimeConfig cfg{};
    OnlineIpEndpoint server_ep{};
    OnlineRoomConfig room_cfg{};
    bool active = false;
    bool join_sent = false;
    bool relay_create_sent = false;
    unsigned lobby_ticks = 0u;
    std::uint64_t local_uid = 0x4341505441494E01ULL;

    void write_transcript_best_effort() noexcept {
        if (cfg.transcript_path.empty() || !session || !session->started()) {
            return;
        }
        try {
            std::string err;
            (void)session->write_transcript_file(cfg.transcript_path, err);
        } catch (...) {
        }
    }
};

ClassicHostOnlineRuntime::ClassicHostOnlineRuntime() : impl_(std::make_unique<Impl>()) {}
ClassicHostOnlineRuntime::~ClassicHostOnlineRuntime() { stop(); }
ClassicHostOnlineRuntime::ClassicHostOnlineRuntime(ClassicHostOnlineRuntime&&) noexcept = default;
ClassicHostOnlineRuntime& ClassicHostOnlineRuntime::operator=(ClassicHostOnlineRuntime&&) noexcept = default;

bool ClassicHostOnlineRuntime::start(const ClassicHostOnlineRuntimeConfig& cfg, std::string& error) {
    stop();
    if (!cfg.enabled()) {
        error.clear();
        return true;
    }
    auto& s = *impl_->session;
    const std::uint16_t bind_port =
        cfg.mode == ClassicHostOnlineRuntimeMode::direct_host ? cfg.host_port : std::uint16_t{0u};
    if (!s.bind(bind_port)) {
        error = "Failed to bind online UDP socket";
        return false;
    }
    impl_->cfg = cfg;
    impl_->lobby_ticks = 0u;
    impl_->join_sent = false;
    impl_->relay_create_sent = false;
    impl_->room_cfg = OnlineRoomConfig{};
    impl_->room_cfg.mode = cfg.rebirth_fx ? OnlineMatchMode::rebirth_fx : OnlineMatchMode::classic_original;
    impl_->room_cfg.participant_cap = 2u;
    impl_->room_cfg.spectator_cap = 2u;
    impl_->room_cfg.redundant_window = 4u;
    impl_->room_cfg.checksum_interval_frames = 10u;
    impl_->room_cfg.rng_seed = cfg.rng_seed;
    impl_->room_cfg.stage_id = cfg.stage_id >= 1u && cfg.stage_id <= 34u ? cfg.stage_id : std::uint8_t{1u};

    if (cfg.mode == ClassicHostOnlineRuntimeMode::direct_host) {
        if (!s.host_open_room(impl_->room_cfg, impl_->local_uid, "P1")) {
            s.close();
            error = "Failed to open online host room";
            return false;
        }
    } else if (cfg.mode == ClassicHostOnlineRuntimeMode::direct_join) {
        const auto ep = classic_host_online_endpoint(cfg.join_host, cfg.join_port);
        if (!ep) {
            s.close();
            error = "Invalid --online-join endpoint";
            return false;
        }
        impl_->server_ep = *ep;
        const OnlineSeat req_seat =
            cfg.seat >= 0 && cfg.seat <= 4 ? static_cast<OnlineSeat>(cfg.seat) : OnlineSeat::unassigned;
        impl_->join_sent = s.send_join_request(impl_->server_ep, cfg.room_code, impl_->local_uid + 1ULL,
                                               "Guest", req_seat, impl_->room_cfg.mode,
                                               impl_->room_cfg.ruleset_crc32);
    } else if (cfg.mode == ClassicHostOnlineRuntimeMode::relay_create) {
        const auto ep = classic_host_online_endpoint(cfg.relay_host, cfg.relay_port);
        if (!ep) {
            s.close();
            error = "Invalid --online-relay endpoint";
            return false;
        }
        impl_->server_ep = *ep;
        impl_->relay_create_sent = s.send_create_room(impl_->server_ep, impl_->local_uid, "P1", impl_->room_cfg);
    } else if (cfg.mode == ClassicHostOnlineRuntimeMode::relay_join) {
        const auto ep = classic_host_online_endpoint(cfg.relay_host, cfg.relay_port);
        if (!ep) {
            s.close();
            error = "Invalid --online-relay endpoint";
            return false;
        }
        impl_->server_ep = *ep;
        const OnlineSeat req_seat =
            cfg.seat >= 0 && cfg.seat <= 4 ? static_cast<OnlineSeat>(cfg.seat) : OnlineSeat::unassigned;
        impl_->join_sent = s.send_join_request(impl_->server_ep, cfg.room_code, impl_->local_uid + 2ULL,
                                               "Peer", req_seat, impl_->room_cfg.mode,
                                               impl_->room_cfg.ruleset_crc32);
    }
    impl_->active = true;
    error.clear();
    return true;
}

void ClassicHostOnlineRuntime::pump(std::uint8_t local_held, std::uint8_t local_pressed) {
    if (!impl_ || !impl_->active || !impl_->session) {
        return;
    }
    auto& s = *impl_->session;
    if (!s.started()) {
        ++impl_->lobby_ticks;
        if (impl_->cfg.mode == ClassicHostOnlineRuntimeMode::direct_host) {
            (void)s.host_serve_joins();
            if (s.room_full()) {
                ClassicHostOnlineMatchSetup setup = s.host_setup();
                if (impl_->cfg.rng_seed != 0u) {
                    setup.rng_seed = impl_->cfg.rng_seed;
                }
                (void)s.begin_match(setup);
            }
        } else {
            if ((impl_->lobby_ticks % 20u) == 0u) {
                if (impl_->cfg.mode == ClassicHostOnlineRuntimeMode::relay_create && !impl_->relay_create_sent) {
                    impl_->relay_create_sent =
                        s.send_create_room(impl_->server_ep, impl_->local_uid, "P1", impl_->room_cfg);
                } else if ((impl_->cfg.mode == ClassicHostOnlineRuntimeMode::direct_join ||
                            impl_->cfg.mode == ClassicHostOnlineRuntimeMode::relay_join) &&
                           s.room_code().empty()) {
                    const OnlineSeat req_seat = impl_->cfg.seat >= 0 && impl_->cfg.seat <= 4
                                                    ? static_cast<OnlineSeat>(impl_->cfg.seat)
                                                    : OnlineSeat::unassigned;
                    impl_->join_sent = s.send_join_request(impl_->server_ep, impl_->cfg.room_code,
                                                           impl_->local_uid + 2ULL, "Peer", req_seat,
                                                           impl_->room_cfg.mode, impl_->room_cfg.ruleset_crc32);
                }
            }
            OnlineRelayJoinResponse resp{};
            if (s.poll_lobby_reply(resp) && resp.accepted) {
                if (impl_->cfg.mode == ClassicHostOnlineRuntimeMode::direct_join) {
                    ClassicHostOnlineMatchSetup setup = ClassicHostOnlineSession::setup_from_reply(resp, 2u);
                    setup.peers[static_cast<std::size_t>(OnlineSeat::host)] = impl_->server_ep;
                    if (impl_->cfg.rng_seed != 0u) {
                        setup.rng_seed = impl_->cfg.rng_seed;
                    }
                    (void)s.begin_match(setup);
                } else {
                    ClassicHostOnlineMatchSetup setup = ClassicHostOnlineSession::setup_from_reply(resp, 2u);
                    setup.relay = impl_->server_ep;
                    if (impl_->cfg.rng_seed != 0u) {
                        setup.rng_seed = impl_->cfg.rng_seed;
                    }
                    (void)s.begin_match(setup);
                }
            }
        }
        return;
    }
    ClassicOnlineBridgeStepResult step_out{};
    (void)s.tick(local_held, local_pressed, step_out);
}

ClassicHostOnlineRuntimeHud ClassicHostOnlineRuntime::hud(ClassicLanguage lang) const {
    ClassicHostOnlineRuntimeHud out{};
    if (!impl_ || !impl_->active || !impl_->session) {
        return out;
    }
    const auto v = classic_host_online_hud_view(*impl_->session, lang);
    out.visible = v.visible;
    out.right_to_left = v.right_to_left;
    out.badge_side = v.badge_side;
    out.desynced = v.sync == ClassicHostOnlineSyncState::desynced;
    out.compact_line = v.compact_line;
    return out;
}

bool ClassicHostOnlineRuntime::active() const noexcept {
    return impl_ && impl_->active && impl_->session && impl_->session->is_bound();
}

std::string ClassicHostOnlineRuntime::room_code() const {
    return (impl_ && impl_->session) ? impl_->session->room_code() : std::string{};
}

std::uint16_t ClassicHostOnlineRuntime::bound_port() const noexcept {
    return (impl_ && impl_->session) ? impl_->session->local_endpoint().port : std::uint16_t{0u};
}

void ClassicHostOnlineRuntime::stop() noexcept {
    if (!impl_) {
        return;
    }
    impl_->write_transcript_best_effort();
    if (impl_->session) {
        impl_->session->close();
    }
    impl_->active = false;
}

} // namespace captain
