// Classic online host adapter (header-only): binds ClassicOnlineMatchBridge to a deterministic
// MatchRuntimeState-backed simulation, parses the --online-* host flags, exports/verifies CMJNLOG1
// transcripts and builds a compact trilingual AR(RTL)/EN/JA online HUD view.
//
// Intended to be included by the SDL2 and Win32 hosts in Phase 2. Nothing here touches an OS socket
// header: all networking goes through captain::online::OnlineUdpTransportPeer (ws2_32 on _WIN32,
// BSD sockets elsewhere, both encapsulated in classic_online_transport.cpp).
//
// Honest fidelity boundaries (see docs/PORT_STATUS.md):
//  * The Classic engine (step_match) is driven with the seat-0 controller bytes every frame. Without
//    original-ROM-derived MatchContent it reports `unsupported` and leaves MatchRuntimeState untouched
//    (atomic), so the match state contributes its canonical CMJMATCH digest but does not advance.
//    This adapter never fabricates match outcomes.
//  * A tiny deterministic "online arena" (4 seat cursors + ball) advances from ALL seats' inputs so the
//    lockstep/rollback/relay stack is exercised end-to-end for 2P-4P. It is an online transport proof,
//    not a Classic gameplay rule.
//  * The current UDP transport binds 127.0.0.1 only; 3P/4P play goes through captain-online-relay.
//  * Heap: the per-frame path (tick/pump/serialize/deserialize/checksum) is allocation-free while
//    step_match reports `unsupported`. When real content makes step_match advance, step_match itself
//    allocates (MatchStepResult copy); that is outside this adapter's control.
#pragma once

#include "captain/classic_localization.hpp"
#include "captain/classic_online_match_bridge.hpp"
#include "captain/classic_online_protocol.hpp"
#include "captain/classic_online_transport.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace captain::host_online {

using namespace ::captain::online;

// =================================================================================================
// 1. CLI configuration
// =================================================================================================

enum class ClassicHostOnlineMode : std::uint8_t {
    off = 0,
    direct_host,  // --online-host <port>: listen on 127.0.0.1:<port>, 2P direct
    direct_join,  // --online-join <host:port> --online-room <code>
    relay_create, // --online-relay <host:port> (no room code): create a room, print its code
    relay_join    // --online-relay <host:port> --online-room <code>
};

struct ClassicHostOnlineConfig {
    ClassicHostOnlineMode mode = ClassicHostOnlineMode::off;
    bool host_set = false;
    bool join_set = false;
    bool relay_set = false;
    std::uint16_t host_port = 0u; // direct host listen port, or local bind port in relay modes
    std::string join_host;
    std::uint16_t join_port = 0u;
    std::string relay_host;
    std::uint16_t relay_port = 0u;
    std::string room_code;
    int seat = -1; // -1 = automatic, otherwise 0..3
    std::string transcript_path;
    ::captain::ClassicLanguage language = ::captain::ClassicLanguage::english;

    bool enabled() const noexcept { return mode != ClassicHostOnlineMode::off; }
};

enum class ClassicHostOnlineArgStatus : std::uint8_t { not_online, consumed, error };

inline const char* classic_host_online_mode_name(ClassicHostOnlineMode mode) noexcept {
    switch (mode) {
        case ClassicHostOnlineMode::off: return "off";
        case ClassicHostOnlineMode::direct_host: return "direct_host";
        case ClassicHostOnlineMode::direct_join: return "direct_join";
        case ClassicHostOnlineMode::relay_create: return "relay_create";
        case ClassicHostOnlineMode::relay_join: return "relay_join";
    }
    return "off";
}

// Parses an unsigned decimal in [lo, hi].
inline bool classic_host_online_parse_uint(std::string_view text, std::uint32_t lo, std::uint32_t hi,
                                           std::uint32_t& out) noexcept {
    if (text.empty() || text.size() > 10u) {
        return false;
    }
    std::uint64_t v = 0u;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        v = v * 10u + static_cast<std::uint64_t>(c - '0');
    }
    if (v < lo || v > hi) {
        return false;
    }
    out = static_cast<std::uint32_t>(v);
    return true;
}

// "host:port" -> host text + port (1..65535).
inline bool classic_host_online_parse_endpoint(std::string_view text, std::string& host,
                                               std::uint16_t& port) {
    const std::size_t colon = text.rfind(':');
    if (colon == std::string_view::npos || colon == 0u) {
        return false;
    }
    std::uint32_t p = 0u;
    if (!classic_host_online_parse_uint(text.substr(colon + 1u), 1u, 65535u, p)) {
        return false;
    }
    host.assign(text.substr(0u, colon));
    port = static_cast<std::uint16_t>(p);
    return true;
}

// "localhost" or dotted IPv4 -> host-order address. No DNS: the transport is IPv4 UDP only.
inline std::optional<std::uint32_t> classic_host_online_resolve_ipv4(std::string_view host) noexcept {
    if (host == "localhost") {
        return 0x7F000001u;
    }
    std::uint32_t addr = 0u;
    std::size_t pos = 0u;
    for (int octet = 0; octet < 4; ++octet) {
        const std::size_t dot = host.find('.', pos);
        const bool last = octet == 3;
        if ((dot == std::string_view::npos) != last) {
            return std::nullopt;
        }
        const std::string_view part =
            host.substr(pos, last ? std::string_view::npos : dot - pos);
        std::uint32_t v = 0u;
        if (!classic_host_online_parse_uint(part, 0u, 255u, v)) {
            return std::nullopt;
        }
        addr = (addr << 8u) | v;
        pos = dot + 1u;
    }
    if (addr == 0u) {
        return std::nullopt;
    }
    return addr;
}

inline std::optional<OnlineIpEndpoint> classic_host_online_endpoint(std::string_view host,
                                                                    std::uint16_t port) noexcept {
    const std::optional<std::uint32_t> ip = classic_host_online_resolve_ipv4(host);
    if (!ip || port == 0u) {
        return std::nullopt;
    }
    return OnlineIpEndpoint{*ip, port, 0u};
}

// Applies one already-split "--online-*" flag. Returns false with `error` set on a bad value.
inline bool classic_host_online_apply(ClassicHostOnlineConfig& cfg, std::string_view flag,
                                      std::string_view value, std::string& error) {
    std::uint32_t n = 0u;
    if (flag == "--online-host") {
        if (!classic_host_online_parse_uint(value, 0u, 65535u, n)) {
            error = "--online-host needs a UDP port 0..65535";
            return false;
        }
        cfg.host_set = true;
        cfg.host_port = static_cast<std::uint16_t>(n);
    } else if (flag == "--online-join") {
        if (!classic_host_online_parse_endpoint(value, cfg.join_host, cfg.join_port) ||
            !classic_host_online_resolve_ipv4(cfg.join_host)) {
            error = "--online-join needs <ipv4|localhost>:<port>";
            return false;
        }
        cfg.join_set = true;
    } else if (flag == "--online-relay") {
        if (!classic_host_online_parse_endpoint(value, cfg.relay_host, cfg.relay_port) ||
            !classic_host_online_resolve_ipv4(cfg.relay_host)) {
            error = "--online-relay needs <ipv4|localhost>:<port>";
            return false;
        }
        cfg.relay_set = true;
    } else if (flag == "--online-room") {
        if (value.size() != kOnlineInviteCodeLength) {
            error = "--online-room needs a 6-character invite code";
            return false;
        }
        std::string code(value);
        for (char& c : code) {
            if (c >= 'a' && c <= 'z') {
                c = static_cast<char>(c - 'a' + 'A');
            }
            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z'))) {
                error = "--online-room code must be letters and digits";
                return false;
            }
        }
        cfg.room_code = std::move(code);
    } else if (flag == "--online-seat") {
        if (!classic_host_online_parse_uint(value, 0u, 3u, n)) {
            error = "--online-seat needs 0..3";
            return false;
        }
        cfg.seat = static_cast<int>(n);
    } else if (flag == "--online-transcript") {
        if (value.empty()) {
            error = "--online-transcript needs a file path";
            return false;
        }
        cfg.transcript_path.assign(value);
    } else {
        return false;
    }
    return true;
}

inline bool classic_host_online_is_flag(std::string_view arg) noexcept {
    return arg == "--online-host" || arg == "--online-join" || arg == "--online-relay" ||
           arg == "--online-room" || arg == "--online-seat" || arg == "--online-transcript";
}

// Consumes argv[index] (and its value) if it is an --online-* flag. Supports "--flag value" and
// "--flag=value". On `consumed`, `index` points at the last consumed argv entry (so a host loop
// `for (i...; ++i)` stays correct).
inline ClassicHostOnlineArgStatus classic_host_online_consume_arg(ClassicHostOnlineConfig& cfg, int argc,
                                                                  const char* const* argv, int& index,
                                                                  std::string& error) {
    if (index < 0 || index >= argc || argv[index] == nullptr) {
        return ClassicHostOnlineArgStatus::not_online;
    }
    std::string_view arg(argv[index]);
    std::string_view flag = arg;
    std::string_view value;
    bool has_inline_value = false;
    const std::size_t eq = arg.find('=');
    if (eq != std::string_view::npos) {
        flag = arg.substr(0u, eq);
        value = arg.substr(eq + 1u);
        has_inline_value = true;
    }
    if (!classic_host_online_is_flag(flag)) {
        return ClassicHostOnlineArgStatus::not_online;
    }
    if (!has_inline_value) {
        if (index + 1 >= argc || argv[index + 1] == nullptr) {
            error = std::string(flag) + " needs a value";
            return ClassicHostOnlineArgStatus::error;
        }
        value = std::string_view(argv[index + 1]);
    }
    if (!classic_host_online_apply(cfg, flag, value, error)) {
        return ClassicHostOnlineArgStatus::error;
    }
    index += has_inline_value ? 0 : 1;
    return ClassicHostOnlineArgStatus::consumed;
}

// Encodes a wide string as UTF-8 (Win32 hosts parse wchar_t argv).
inline std::string classic_host_online_utf8_from_wide(const wchar_t* text) {
    std::string out;
    if (text == nullptr) {
        return out;
    }
    for (std::size_t i = 0u; text[i] != L'\0'; ++i) {
        std::uint32_t cp = static_cast<std::uint32_t>(text[i]);
        if (cp >= 0xD800u && cp <= 0xDBFFu && text[i + 1u] >= 0xDC00u && text[i + 1u] <= 0xDFFFu) {
            cp = 0x10000u + ((cp - 0xD800u) << 10u) + (static_cast<std::uint32_t>(text[i + 1u]) - 0xDC00u);
            ++i;
        }
        if (cp < 0x80u) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800u) {
            out.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp < 0x10000u) {
            out.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xF0u | (cp >> 18u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }
    return out;
}

inline ClassicHostOnlineArgStatus classic_host_online_consume_arg(ClassicHostOnlineConfig& cfg, int argc,
                                                                  const wchar_t* const* argv, int& index,
                                                                  std::string& error) {
    if (index < 0 || index >= argc || argv[index] == nullptr) {
        return ClassicHostOnlineArgStatus::not_online;
    }
    const std::string arg = classic_host_online_utf8_from_wide(argv[index]);
    const std::size_t eq = arg.find('=');
    const std::string flag = arg.substr(0u, eq);
    if (!classic_host_online_is_flag(flag)) {
        return ClassicHostOnlineArgStatus::not_online;
    }
    std::string value;
    bool inline_value = false;
    if (eq != std::string::npos) {
        value = arg.substr(eq + 1u);
        inline_value = true;
    } else {
        if (index + 1 >= argc || argv[index + 1] == nullptr) {
            error = flag + " needs a value";
            return ClassicHostOnlineArgStatus::error;
        }
        value = classic_host_online_utf8_from_wide(argv[index + 1]);
    }
    if (!classic_host_online_apply(cfg, flag, value, error)) {
        return ClassicHostOnlineArgStatus::error;
    }
    index += inline_value ? 0 : 1;
    return ClassicHostOnlineArgStatus::consumed;
}

// Parses every --online-* flag in argv and ignores everything else. Calls finalize.
inline bool classic_host_online_parse_args(ClassicHostOnlineConfig& cfg, int argc, const char* const* argv,
                                           std::string& error);

// Resolves the connection mode and rejects contradictory flag combinations.
inline bool classic_host_online_finalize_impl(ClassicHostOnlineConfig& cfg, std::string& error) {
    cfg.mode = ClassicHostOnlineMode::off;
    if (!cfg.host_set && !cfg.join_set && !cfg.relay_set) {
        if (!cfg.room_code.empty() || cfg.seat >= 0 || !cfg.transcript_path.empty()) {
            error = "--online-room/--online-seat/--online-transcript need --online-host, --online-join or "
                    "--online-relay";
            return false;
        }
        return true;
    }
    if (cfg.host_set && cfg.join_set) {
        error = "--online-host and --online-join are mutually exclusive";
        return false;
    }
    if (cfg.join_set && cfg.relay_set) {
        error = "--online-join and --online-relay are mutually exclusive";
        return false;
    }
    if (cfg.relay_set) {
        cfg.mode = cfg.room_code.empty() ? ClassicHostOnlineMode::relay_create
                                         : ClassicHostOnlineMode::relay_join;
    } else if (cfg.join_set) {
        cfg.mode = ClassicHostOnlineMode::direct_join;
        if (cfg.room_code.empty()) {
            error = "--online-join needs --online-room <code>";
            return false;
        }
    } else {
        cfg.mode = ClassicHostOnlineMode::direct_host;
        if (!cfg.room_code.empty()) {
            error = "--online-room is assigned by the host; it cannot be set with --online-host";
            return false;
        }
    }
    if ((cfg.mode == ClassicHostOnlineMode::direct_host || cfg.mode == ClassicHostOnlineMode::relay_create) &&
        cfg.seat > 0) {
        error = "the room creator always plays seat 0";
        return false;
    }
    if (cfg.mode == ClassicHostOnlineMode::direct_join && cfg.seat == 0) {
        error = "a joining player cannot take seat 0 (the host seat)";
        return false;
    }
    return true;
}

inline bool classic_host_online_finalize(ClassicHostOnlineConfig& cfg, std::string& error) {
    if (!classic_host_online_finalize_impl(cfg, error)) {
        cfg.mode = ClassicHostOnlineMode::off;
        return false;
    }
    return true;
}

inline bool classic_host_online_parse_args(ClassicHostOnlineConfig& cfg, int argc, const char* const* argv,
                                           std::string& error) {
    for (int i = 0; i < argc; ++i) {
        const ClassicHostOnlineArgStatus st = classic_host_online_consume_arg(cfg, argc, argv, i, error);
        if (st == ClassicHostOnlineArgStatus::error) {
            return false;
        }
    }
    return classic_host_online_finalize(cfg, error);
}

// =================================================================================================
// 2. Deterministic simulation bound to MatchRuntimeState
// =================================================================================================

inline constexpr std::int32_t kArenaWidth = 320;
inline constexpr std::int32_t kArenaHeight = 200;
inline constexpr std::int32_t kArenaGoalTop = 72;
inline constexpr std::int32_t kArenaGoalBottom = 128;
inline constexpr std::uint32_t kSnapshotMagic = 0x4E534843u; // "CHSN"
inline constexpr std::uint32_t kSnapshotHandleBytes = 20u;
inline constexpr std::size_t kSnapshotRingSize = 32u;
inline constexpr std::uint8_t kButtonA = 0x01u;
inline constexpr std::uint8_t kButtonB = 0x02u;
inline constexpr std::uint8_t kButtonUp = 0x10u;
inline constexpr std::uint8_t kButtonDown = 0x20u;
inline constexpr std::uint8_t kButtonLeft = 0x40u;
inline constexpr std::uint8_t kButtonRight = 0x80u;

struct ClassicHostOnlineArenaSeat {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::uint8_t last_held = 0u;
    std::uint16_t kicks = 0u;
};

struct ClassicHostOnlineArena {
    std::array<ClassicHostOnlineArenaSeat, kOnlineMaxActiveSeats> seats{};
    std::int16_t ball_x = static_cast<std::int16_t>(kArenaWidth / 2);
    std::int16_t ball_y = static_cast<std::int16_t>(kArenaHeight / 2);
    std::int16_t ball_vx = 0;
    std::int16_t ball_vy = 0;
    std::array<std::uint8_t, 2> score{};
    std::uint32_t rng = 1u;
};

inline void classic_host_online_arena_reset(ClassicHostOnlineArena& a, std::uint32_t seed) noexcept {
    a = ClassicHostOnlineArena{};
    a.rng = seed == 0u ? 0x9E3779B9u : seed;
    a.seats[0] = {80, 100, 0u, 0u};
    a.seats[1] = {240, 100, 0u, 0u};
    a.seats[2] = {80, 150, 0u, 0u};
    a.seats[3] = {240, 50, 0u, 0u};
}

inline std::int32_t classic_host_online_sign(std::int32_t v) noexcept { return v > 0 ? 1 : (v < 0 ? -1 : 0); }

inline void classic_host_online_arena_step(ClassicHostOnlineArena& a, std::uint32_t frame,
                                           const OnlineConfirmedFrameInputs& in) noexcept {
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if ((in.active_seat_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
            continue;
        }
        ClassicHostOnlineArenaSeat& s = a.seats[i];
        const std::uint8_t held = in.inputs[i].held;
        const std::int32_t dx = ((held & kButtonRight) != 0u ? 1 : 0) - ((held & kButtonLeft) != 0u ? 1 : 0);
        const std::int32_t dy = ((held & kButtonDown) != 0u ? 1 : 0) - ((held & kButtonUp) != 0u ? 1 : 0);
        s.x = static_cast<std::int16_t>(std::clamp<std::int32_t>(s.x + dx * 3, 0, kArenaWidth - 1));
        s.y = static_cast<std::int16_t>(std::clamp<std::int32_t>(s.y + dy * 3, 0, kArenaHeight - 1));
        s.last_held = held;
        if ((in.inputs[i].pressed & kButtonA) != 0u) {
            const std::int32_t ox = a.ball_x - s.x;
            const std::int32_t oy = a.ball_y - s.y;
            if (ox * ox + oy * oy <= 20 * 20) {
                a.rng = a.rng * 1664525u + 1013904223u;
                const std::int32_t jitter = static_cast<std::int32_t>((a.rng >> 24u) & 3u) - 1;
                std::int32_t kx = dx * 6;
                std::int32_t ky = dy * 6 + jitter;
                if (dx == 0 && dy == 0) {
                    kx = (i & 1u) != 0u ? -3 : 3;
                }
                a.ball_vx = static_cast<std::int16_t>(kx);
                a.ball_vy = static_cast<std::int16_t>(ky);
                ++s.kicks;
            }
        }
    }
    std::int32_t bx = a.ball_x + a.ball_vx;
    std::int32_t by = a.ball_y + a.ball_vy;
    std::int32_t vx = a.ball_vx;
    std::int32_t vy = a.ball_vy;
    if (by < 0) {
        by = -by;
        vy = -vy;
    } else if (by >= kArenaHeight) {
        by = 2 * (kArenaHeight - 1) - by;
        vy = -vy;
    }
    if (bx < 0 || bx >= kArenaWidth) {
        if (by >= kArenaGoalTop && by <= kArenaGoalBottom) {
            const std::size_t scorer = bx < 0 ? 1u : 0u;
            if (a.score[scorer] != 255u) {
                ++a.score[scorer];
            }
            bx = kArenaWidth / 2;
            by = kArenaHeight / 2;
            vx = 0;
            vy = 0;
        } else {
            bx = bx < 0 ? -bx : 2 * (kArenaWidth - 1) - bx;
            vx = -vx;
        }
    }
    if ((frame & 3u) == 3u) {
        vx -= classic_host_online_sign(vx);
        vy -= classic_host_online_sign(vy);
    }
    a.ball_x = static_cast<std::int16_t>(std::clamp<std::int32_t>(bx, 0, kArenaWidth - 1));
    a.ball_y = static_cast<std::int16_t>(std::clamp<std::int32_t>(by, 0, kArenaHeight - 1));
    a.ball_vx = static_cast<std::int16_t>(vx);
    a.ball_vy = static_cast<std::int16_t>(vy);
}

// Fixed non-zero content identity for online match snapshots (write_match_save rejects an all-zero one).
inline const ::captain::MatchContentIdentity& classic_host_online_identity() {
    static const ::captain::MatchContentIdentity id =
        ::captain::match_content_identity("CMJ-ONLINE-HOST-1", std::nullopt, std::nullopt);
    return id;
}

// Canonical CMJMATCH digest of a MatchRuntimeState: FNV-1a-64 over write_match_save() bytes with the
// online identity. Allocates (ostringstream), so it is only recomputed when the match changes.
inline bool classic_host_online_match_digest(const ::captain::MatchRuntimeState& state,
                                             std::uint64_t& out) noexcept {
    try {
        std::ostringstream oss(std::ios::binary);
        ::captain::write_match_save(oss, state, classic_host_online_identity());
        const std::string bytes = oss.str();
        out = compute_fnv1a_64(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
        return true;
    } catch (...) {
        out = 0xBAD0CAFEBAD0CAFEULL;
        return false;
    }
}

struct ClassicHostOnlineSimState {
    ::captain::MatchRuntimeState match{};
    ClassicHostOnlineArena arena{};
    std::uint32_t frame = 0u;
    std::uint32_t match_steps_advanced = 0u;
    std::uint64_t match_digest = 0u;
    std::uint64_t input_chain = 0xCBF29CE484222325ULL;
};

namespace detail {

inline void put_u16(std::uint8_t* p, std::uint32_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v & 0xFFu);
    p[1] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
}
inline void put_u32(std::uint8_t* p, std::uint32_t v) noexcept {
    put_u16(p, v & 0xFFFFu);
    put_u16(p + 2u, (v >> 16u) & 0xFFFFu);
}
inline void put_u64(std::uint8_t* p, std::uint64_t v) noexcept {
    put_u32(p, static_cast<std::uint32_t>(v & 0xFFFFFFFFu));
    put_u32(p + 4u, static_cast<std::uint32_t>(v >> 32u));
}
inline std::uint32_t get_u32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8u) |
           (static_cast<std::uint32_t>(p[2]) << 16u) | (static_cast<std::uint32_t>(p[3]) << 24u);
}
inline std::uint64_t get_u64(const std::uint8_t* p) noexcept {
    return static_cast<std::uint64_t>(get_u32(p)) | (static_cast<std::uint64_t>(get_u32(p + 4u)) << 32u);
}

} // namespace detail

// Canonical 64-bit hash of the whole online simulation state (match digest + arena + input chain).
inline std::uint64_t classic_host_online_state_checksum(const ClassicHostOnlineSimState& s) noexcept {
    std::array<std::uint8_t, 160> buf{};
    std::size_t n = 0u;
    detail::put_u32(buf.data() + n, 0x534F4843u); // "CHOS"
    n += 4u;
    detail::put_u32(buf.data() + n, s.frame);
    n += 4u;
    detail::put_u32(buf.data() + n, s.match_steps_advanced);
    n += 4u;
    detail::put_u64(buf.data() + n, s.match_digest);
    n += 8u;
    detail::put_u64(buf.data() + n, s.input_chain);
    n += 8u;
    for (const ClassicHostOnlineArenaSeat& seat : s.arena.seats) {
        detail::put_u16(buf.data() + n, static_cast<std::uint16_t>(seat.x));
        n += 2u;
        detail::put_u16(buf.data() + n, static_cast<std::uint16_t>(seat.y));
        n += 2u;
        buf[n++] = seat.last_held;
        detail::put_u16(buf.data() + n, seat.kicks);
        n += 2u;
    }
    detail::put_u16(buf.data() + n, static_cast<std::uint16_t>(s.arena.ball_x));
    n += 2u;
    detail::put_u16(buf.data() + n, static_cast<std::uint16_t>(s.arena.ball_y));
    n += 2u;
    detail::put_u16(buf.data() + n, static_cast<std::uint16_t>(s.arena.ball_vx));
    n += 2u;
    detail::put_u16(buf.data() + n, static_cast<std::uint16_t>(s.arena.ball_vy));
    n += 2u;
    buf[n++] = s.arena.score[0];
    buf[n++] = s.arena.score[1];
    detail::put_u32(buf.data() + n, s.arena.rng);
    n += 4u;
    return compute_fnv1a_64(buf.data(), n);
}

// Owns the live simulation plus a fixed snapshot ring. ClassicOnlineSimHooks point at one of these.
class ClassicHostOnlineSimContext {
public:
    struct Telemetry {
        std::uint32_t rollback_events = 0u;
        std::uint32_t last_rollback_depth = 0u;
        std::uint32_t max_rollback_depth = 0u;
        std::uint32_t desync_events = 0u;
        std::uint32_t snapshots_taken = 0u;
        std::uint32_t snapshots_restored = 0u;
        std::uint32_t restore_rejects = 0u;
        std::uint32_t match_steps_unsupported = 0u;
        DesyncReport last_desync{};
    };

    explicit ClassicHostOnlineSimContext(std::uint32_t seed = 0u)
        : scratch_(std::make_unique<::captain::MatchStepResult>()),
          ring_(std::make_unique<std::array<Slot, kSnapshotRingSize>>()) {
        reserve_vectors(state_.match);
        reserve_vectors(scratch_->state);
        for (Slot& s : *ring_) {
            reserve_vectors(s.state.match);
        }
        reset(seed);
    }

    ClassicHostOnlineSimContext(const ClassicHostOnlineSimContext&) = delete;
    ClassicHostOnlineSimContext& operator=(const ClassicHostOnlineSimContext&) = delete;

    void reset(std::uint32_t seed) {
        state_.match = ::captain::MatchRuntimeState{};
        reserve_vectors(state_.match);
        classic_host_online_arena_reset(state_.arena, seed);
        state_.frame = 0u;
        state_.match_steps_advanced = 0u;
        state_.input_chain = 0xCBF29CE484222325ULL;
        (void)classic_host_online_match_digest(state_.match, state_.match_digest);
        telemetry_ = Telemetry{};
        generation_counter_ = 0u;
        for (Slot& s : *ring_) {
            s.valid = false;
            s.generation = 0u;
        }
    }

    ClassicHostOnlineSimState& state() noexcept { return state_; }
    const ClassicHostOnlineSimState& state() const noexcept { return state_; }
    const Telemetry& telemetry() const noexcept { return telemetry_; }
    std::uint64_t checksum() const noexcept { return classic_host_online_state_checksum(state_); }

    void set_content(const ::captain::MatchContent* content) noexcept { content_ = content; }
    void set_drive_match(bool drive) noexcept { drive_match_ = drive; }
    bool drive_match() const noexcept { return drive_match_; }
    void set_match_seat(std::uint8_t seat_index) noexcept { match_seat_ = seat_index & 3u; }

    // Replaces the Classic match state (late-join / reconnect import) and refreshes its digest.
    bool adopt_match(const ::captain::MatchRuntimeState& m) {
        state_.match = m;
        return classic_host_online_match_digest(state_.match, state_.match_digest);
    }

    ClassicOnlineSimHooks hooks() noexcept {
        ClassicOnlineSimHooks h{};
        h.user_data = this;
        h.step_frame = &ClassicHostOnlineSimContext::hook_step;
        h.checksum64 = &ClassicHostOnlineSimContext::hook_checksum;
        h.serialize_state = &ClassicHostOnlineSimContext::hook_serialize;
        h.deserialize_state = &ClassicHostOnlineSimContext::hook_deserialize;
        h.on_desync = &ClassicHostOnlineSimContext::hook_desync;
        h.on_rollback = &ClassicHostOnlineSimContext::hook_rollback;
        return h;
    }

    bool step(std::uint32_t frame, const OnlineConfirmedFrameInputs& in) noexcept {
        state_.frame = frame + 1u;
        classic_host_online_arena_step(state_.arena, frame, in);
        for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
            if ((in.active_seat_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                continue;
            }
            std::array<std::uint8_t, 3> b{in.inputs[i].held, in.inputs[i].pressed, i};
            state_.input_chain = compute_fnv1a_64(b.data(), b.size(), state_.input_chain);
        }
        if (drive_match_) {
            step_match_layer(in);
        }
        return true;
    }

private:
    struct Slot {
        bool valid = false;
        std::uint32_t generation = 0u;
        std::uint64_t checksum = 0u;
        ClassicHostOnlineSimState state{};
    };

    static void reserve_vectors(::captain::MatchRuntimeState& m) {
        m.flight_defenders.reserve(32u);
        m.processed_flight_defenders.reserve(32u);
    }

    void step_match_layer(const OnlineConfirmedFrameInputs& in) noexcept {
        if (content_ == nullptr) {
            // Without original-ROM-derived MatchContent step_match reports `unsupported(content)` and
            // leaves the state untouched (it also costs one heap allocation per call), so short-circuit.
            ++telemetry_.match_steps_unsupported;
            return;
        }
        try {
            const ::captain::MatchInput input{
                ::captain::MatchInputKind::tick, state_.match.last_sequence + 1u,
                in.inputs[match_seat_].held, in.inputs[match_seat_].pressed, ::captain::MatchAction::none,
                std::nullopt};
            *scratch_ = ::captain::step_match(state_.match, input, *content_);
            if (scratch_->unsupported.has_value()) {
                ++telemetry_.match_steps_unsupported; // atomic: match state untouched
                return;
            }
            state_.match = scratch_->state;
            ++state_.match_steps_advanced;
            (void)classic_host_online_match_digest(state_.match, state_.match_digest);
        } catch (...) {
            ++telemetry_.match_steps_unsupported;
        }
    }

    static bool hook_step(void* ud, std::uint32_t frame, const OnlineConfirmedFrameInputs& in) noexcept {
        return static_cast<ClassicHostOnlineSimContext*>(ud)->step(frame, in);
    }
    static std::uint64_t hook_checksum(void* ud) noexcept {
        return static_cast<const ClassicHostOnlineSimContext*>(ud)->checksum();
    }
    static std::uint32_t hook_serialize(void* ud, std::uint8_t* out, std::uint32_t cap) noexcept {
        auto* self = static_cast<ClassicHostOnlineSimContext*>(ud);
        if (out == nullptr || cap < kSnapshotHandleBytes) {
            return 0u;
        }
        try {
            const std::uint32_t gen = ++self->generation_counter_;
            Slot& slot = (*self->ring_)[gen % kSnapshotRingSize];
            slot.state = self->state_;
            slot.generation = gen;
            slot.checksum = self->checksum();
            slot.valid = true;
            detail::put_u32(out, kSnapshotMagic);
            detail::put_u32(out + 4u, gen);
            detail::put_u32(out + 8u, self->state_.frame);
            detail::put_u64(out + 12u, slot.checksum);
            ++self->telemetry_.snapshots_taken;
            return kSnapshotHandleBytes;
        } catch (...) {
            return 0u;
        }
    }
    static bool hook_deserialize(void* ud, const std::uint8_t* bytes, std::uint32_t size) noexcept {
        auto* self = static_cast<ClassicHostOnlineSimContext*>(ud);
        if (bytes == nullptr || size != kSnapshotHandleBytes || detail::get_u32(bytes) != kSnapshotMagic) {
            ++self->telemetry_.restore_rejects;
            return false;
        }
        const std::uint32_t gen = detail::get_u32(bytes + 4u);
        const std::uint64_t cs = detail::get_u64(bytes + 12u);
        const Slot& slot = (*self->ring_)[gen % kSnapshotRingSize];
        if (!slot.valid || slot.generation != gen || slot.checksum != cs ||
            classic_host_online_state_checksum(slot.state) != cs) {
            ++self->telemetry_.restore_rejects;
            return false;
        }
        try {
            self->state_ = slot.state;
        } catch (...) {
            ++self->telemetry_.restore_rejects;
            return false;
        }
        ++self->telemetry_.snapshots_restored;
        return true;
    }
    static void hook_desync(void* ud, const DesyncReport& report) noexcept {
        auto* self = static_cast<ClassicHostOnlineSimContext*>(ud);
        ++self->telemetry_.desync_events;
        self->telemetry_.last_desync = report;
    }
    static void hook_rollback(void* ud, std::uint32_t, std::uint32_t, std::uint32_t depth) noexcept {
        auto* self = static_cast<ClassicHostOnlineSimContext*>(ud);
        ++self->telemetry_.rollback_events;
        self->telemetry_.last_rollback_depth = depth;
        self->telemetry_.max_rollback_depth = std::max(self->telemetry_.max_rollback_depth, depth);
    }

    ClassicHostOnlineSimState state_{};
    Telemetry telemetry_{};
    std::unique_ptr<::captain::MatchStepResult> scratch_;
    const ::captain::MatchContent* content_ = nullptr;
    std::unique_ptr<std::array<Slot, kSnapshotRingSize>> ring_;
    std::uint32_t generation_counter_ = 0u;
    bool drive_match_ = true;
    std::uint8_t match_seat_ = 0u;
};

// =================================================================================================
// 3. Session: lobby handshake + bridge + transcript + HUD data
// =================================================================================================

struct ClassicHostOnlineMatchSetup {
    std::uint64_t session_id = 0u;
    OnlineSeat local_seat = OnlineSeat::host;
    std::uint8_t active_seat_mask = 0x03u;
    std::uint8_t redundant_window = 6u;
    std::uint8_t input_delay_frames = 0u;
    std::uint8_t checksum_interval_frames = 10u;
    bool rollback = true;
    std::uint8_t max_rollback_frames = 12u;
    std::uint8_t speculative_lead_limit = 6u;
    bool record_transcript = true;
    std::uint32_t rng_seed = 0u; // 0 = derive from session_id (identical on every peer)
    OnlineIpEndpoint relay{};    // valid() => every packet goes through the relay broker
    std::array<OnlineIpEndpoint, 5> peers{}; // direct mode: endpoint per seat value 0..4
};

inline std::uint32_t classic_host_online_seed_from_session(std::uint64_t session_id) noexcept {
    const std::uint32_t seed =
        static_cast<std::uint32_t>(session_id & 0xFFFFFFFFu) ^ static_cast<std::uint32_t>(session_id >> 32u) ^
        0xC1A55100u;
    return seed == 0u ? 1u : seed;
}

enum class ClassicHostOnlineSyncState : std::uint8_t { connecting, waiting, in_sync, desynced };

class ClassicHostOnlineSession {
public:
    ClassicHostOnlineSession()
        : bridge_(std::make_unique<ClassicOnlineMatchBridge>()),
          sim_(std::make_unique<ClassicHostOnlineSimContext>()) {}
    ~ClassicHostOnlineSession() { close(); }
    ClassicHostOnlineSession(const ClassicHostOnlineSession&) = delete;
    ClassicHostOnlineSession& operator=(const ClassicHostOnlineSession&) = delete;

    // ---- socket ---------------------------------------------------------------------------
    bool bind(std::uint16_t port = 0u) noexcept { return bridge_->bind_localhost(port); }
    void close() noexcept {
        if (bridge_) {
            bridge_->close();
        }
        started_ = false;
    }
    bool is_bound() const noexcept { return bridge_->is_bound(); }
    OnlineIpEndpoint local_endpoint() const noexcept { return bridge_->local_endpoint(); }

    // ---- lobby: direct host ---------------------------------------------------------------
    bool host_open_room(const OnlineRoomConfig& cfg, std::uint64_t host_uid, std::string_view tag) {
        room_dir_ = std::make_unique<OnlineRoomDirectory>(0x434F4E4CULL ^ host_uid, std::uint16_t{0x1A2Bu});
        if (room_dir_->create_invited_room(cfg, host_uid, tag, room_) != OnlineRoomRejectReason::none) {
            room_dir_.reset();
            return false;
        }
        room_open_ = true;
        room_code_.assign(room_.invite_code.text.data(), kOnlineInviteCodeLength);
        peers_.fill(OnlineIpEndpoint{});
        local_seat_ = OnlineSeat::host;
        return true;
    }
    bool room_open() const noexcept { return room_open_; }
    const OnlineRoomState& room() const noexcept { return room_; }
    bool room_full() const noexcept {
        return room_open_ && room_.participant_count >= room_.config.participant_cap;
    }

    // Serves pending join requests on the bound socket. Returns the number of accepted joins.
    std::size_t host_serve_joins() noexcept {
        if (!room_open_ || !room_dir_) {
            return 0u;
        }
        std::size_t accepted = 0u;
        OnlineWireFrame frame{};
        OnlineIpEndpoint sender{};
        OnlineDecodedPacket dec{};
        for (unsigned n = 0u; n < 16u && bridge_->transport_mut().poll_raw_frame(frame, sender); ++n) {
            if (decode_wire_packet(frame.bytes.data(), frame.size, dec) != OnlineWireStatus::ok ||
                dec.header.type != OnlinePacketType::room_join_request || dec.header.payload_size != 44u ||
                dec.payload[7] > 1u) {
                continue;
            }
            const std::string_view code(reinterpret_cast<const char*>(dec.payload.data()), kOnlineInviteCodeLength);
            const OnlineSeat req_seat = static_cast<OnlineSeat>(dec.payload[6]);
            const OnlineMatchMode mode = static_cast<OnlineMatchMode>(dec.payload[7]);
            const std::uint32_t ruleset = detail::get_u32(dec.payload.data() + 8u);
            const std::uint64_t uid = detail::get_u64(dec.payload.data() + 12u);
            std::array<char, kOnlineMaxTagBytes> tag_buf{};
            std::memcpy(tag_buf.data(), dec.payload.data() + 20u, kOnlineMaxTagBytes);
            tag_buf[kOnlineMaxTagBytes - 1u] = '\0';

            OnlineSeat assigned = OnlineSeat::unassigned;
            OnlineRoomState after{};
            const OnlineRoomRejectReason rr = room_dir_->join_room_by_code(
                code, uid, std::string_view(tag_buf.data()), req_seat, mode, ruleset, assigned, after);
            OnlineRelayJoinResponse resp{};
            if (rr == OnlineRoomRejectReason::none) {
                room_ = after;
                resp.accepted = true;
                resp.assigned_seat = assigned;
                resp.lobby_state = after.lobby_state;
                resp.active_seat_mask = after.active_seat_mask;
                resp.stage_id = after.config.stage_id;
                resp.mode = after.config.mode;
                resp.session_id = after.session_id;
                resp.invite_code = after.invite_code;
                const std::uint8_t idx = static_cast<std::uint8_t>(assigned);
                if (idx < peers_.size()) {
                    peers_[idx] = sender;
                }
                ++accepted;
            } else {
                resp.accepted = false;
                resp.reject_reason = rr;
            }
            send_join_reply(sender, resp);
        }
        return accepted;
    }

    // ---- lobby: client / relay ------------------------------------------------------------
    bool send_create_room(const OnlineIpEndpoint& server, std::uint64_t uid, std::string_view tag,
                          const OnlineRoomConfig& cfg) noexcept {
        OnlineWireFrame wf{};
        return build_relay_create_room_packet(uid, tag, cfg, ++tx_sequence_, wf) &&
               bridge_->transport_mut().send_frame_to_endpoint(server, wf);
    }
    bool send_join_request(const OnlineIpEndpoint& server, std::string_view code, std::uint64_t uid,
                           std::string_view tag, OnlineSeat requested, OnlineMatchMode mode,
                           std::uint32_t ruleset_crc32) noexcept {
        OnlineWireFrame wf{};
        return build_relay_join_room_packet(code, uid, tag, requested, mode, ruleset_crc32, ++tx_sequence_, wf) &&
               bridge_->transport_mut().send_frame_to_endpoint(server, wf);
    }
    // Polls one lobby reply (create/join/matchmaking). Non-reply datagrams are dropped.
    bool poll_lobby_reply(OnlineRelayJoinResponse& out) noexcept {
        OnlineWireFrame frame{};
        OnlineIpEndpoint sender{};
        while (bridge_->transport_mut().poll_raw_frame(frame, sender)) {
            OnlineRelayJoinResponse resp{};
            if (!decode_relay_join_response(frame, resp)) {
                continue;
            }
            last_reply_ = resp;
            if (resp.accepted) {
                local_seat_ = resp.assigned_seat;
                session_id_ = resp.session_id;
                room_code_.assign(resp.invite_code.text.data(), kOnlineInviteCodeLength);
            }
            out = resp;
            return true;
        }
        return false;
    }

    // ---- match ------------------------------------------------------------------------------
    static ClassicHostOnlineMatchSetup setup_from_room(const OnlineRoomState& room, OnlineSeat local) noexcept {
        ClassicHostOnlineMatchSetup s{};
        s.session_id = room.session_id;
        s.local_seat = local;
        s.active_seat_mask = room.active_seat_mask;
        s.redundant_window = room.config.redundant_window == 0u ? std::uint8_t{4u} : room.config.redundant_window;
        s.input_delay_frames = room.config.input_delay_frames;
        s.checksum_interval_frames = room.config.checksum_interval_frames == 0u ? std::uint8_t{10u}
                                                                              : room.config.checksum_interval_frames;
        return s;
    }
    // `participants` (2..4) fixes the lockstep seat mask for the whole room. The join reply only carries
    // the seats occupied at join time, so every peer must agree on the room size out of band; 0 keeps
    // the reply mask (correct only for the last seat to join).
    static ClassicHostOnlineMatchSetup setup_from_reply(const OnlineRelayJoinResponse& r,
                                                        std::uint8_t participants = 0u) noexcept {
        ClassicHostOnlineMatchSetup s{};
        s.session_id = r.session_id;
        s.local_seat = r.assigned_seat;
        s.active_seat_mask = participants >= 2u && participants <= kOnlineMaxActiveSeats
                                 ? static_cast<std::uint8_t>((1u << participants) - 1u)
                                 : r.active_seat_mask;
        return s;
    }
    // Direct host: fills the endpoint of every seat that joined through host_serve_joins().
    ClassicHostOnlineMatchSetup host_setup() const noexcept {
        ClassicHostOnlineMatchSetup s = setup_from_room(room_, OnlineSeat::host);
        s.peers = peers_;
        return s;
    }

    bool begin_match(const ClassicHostOnlineMatchSetup& setup) noexcept {
        started_ = false;
        const std::uint32_t seed =
            setup.rng_seed != 0u ? setup.rng_seed : classic_host_online_seed_from_session(setup.session_id);
        try {
            sim_->reset(seed);
        } catch (...) {
            return false;
        }
        rng_seed_ = seed;
        std::uint8_t mask = 0u;
        if (setup.relay.valid()) {
            // One registered "seat" carries everything to the relay; the relay fans out to the room.
            for (std::uint8_t s = 0u; s < kOnlineMaxActiveSeats; ++s) {
                if ((setup.active_seat_mask & static_cast<std::uint8_t>(1u << s)) != 0u &&
                    s != static_cast<std::uint8_t>(setup.local_seat)) {
                    if (!bridge_->set_peer_endpoint(static_cast<OnlineSeat>(s), setup.relay)) {
                        return false;
                    }
                    mask = static_cast<std::uint8_t>(1u << s);
                    break;
                }
            }
        } else {
            for (std::uint8_t s = 0u; s < setup.peers.size(); ++s) {
                if (setup.peers[s].valid() && s != static_cast<std::uint8_t>(setup.local_seat)) {
                    if (!bridge_->set_peer_endpoint(static_cast<OnlineSeat>(s), setup.peers[s])) {
                        return false;
                    }
                    mask = static_cast<std::uint8_t>(mask | (1u << s));
                }
            }
        }
        if (mask == 0u) {
            return false;
        }
        ClassicOnlineMatchBridgeConfig cfg{};
        cfg.lockstep = OnlineLockstepConfig{setup.session_id,
                                            setup.local_seat,
                                            setup.active_seat_mask,
                                            setup.redundant_window,
                                            setup.input_delay_frames,
                                            setup.checksum_interval_frames,
                                            180u,
                                            true};
        cfg.max_rollback_frames = setup.max_rollback_frames;
        cfg.speculative_lead_limit = setup.speculative_lead_limit;
        cfg.enable_rollback = setup.rollback;
        cfg.record_transcript = setup.record_transcript;
        cfg.broadcast_seat_mask = mask;
        if (!bridge_->initialize_match(cfg)) {
            return false;
        }
        setup_ = setup;
        session_id_ = setup.session_id;
        local_seat_ = setup.local_seat;
        started_ = true;
        return true;
    }
    bool started() const noexcept { return started_; }

    // ---- per-frame path (allocation-free while step_match reports `unsupported`) -------------
    bool tick(std::uint8_t held, std::uint8_t pressed, ClassicOnlineBridgeStepResult& out) noexcept {
        if (!started_) {
            return false;
        }
        const bool ok = bridge_->tick_frame(held, pressed, sim_->hooks(), out);
        if (ok) {
            last_result_ = out;
        }
        return ok;
    }
    // Pumps the socket and resolves pending rollbacks without advancing a new frame.
    void pump(ClassicOnlineBridgeStepResult& out) noexcept {
        if (!started_) {
            return;
        }
        (void)bridge_->pump_network();
        (void)bridge_->resolve_pending_rollback(sim_->hooks(), out);
    }

    // ---- state access -----------------------------------------------------------------------
    ClassicOnlineSimHooks hooks() noexcept { return sim_->hooks(); }
    ClassicHostOnlineSimContext& sim() noexcept { return *sim_; }
    const ClassicHostOnlineSimContext& sim() const noexcept { return *sim_; }
    ClassicOnlineMatchBridge& bridge() noexcept { return *bridge_; }
    const ClassicOnlineMatchBridge& bridge() const noexcept { return *bridge_; }
    std::uint64_t checksum() const noexcept { return sim_->checksum(); }
    std::uint32_t sim_frame() const noexcept { return sim_->state().frame; }
    std::uint32_t confirmed_frame() const noexcept { return bridge_->confirmed_frame(); }
    std::uint32_t speculative_frame() const noexcept { return bridge_->speculative_frame(); }
    bool desync_detected() const noexcept { return bridge_->desync_detected(); }
    OnlineSeat local_seat() const noexcept { return local_seat_; }
    std::uint64_t session_id() const noexcept { return session_id_; }
    const std::string& room_code() const noexcept { return room_code_; }
    const OnlineRelayJoinResponse& last_reply() const noexcept { return last_reply_; }
    const ClassicOnlineBridgeStepResult& last_result() const noexcept { return last_result_; }
    const ClassicHostOnlineMatchSetup& setup() const noexcept { return setup_; }
    std::uint32_t rng_seed() const noexcept { return rng_seed_; }
    const OnlineIpEndpoint& peer(OnlineSeat seat) const noexcept {
        static const OnlineIpEndpoint none{};
        const std::uint8_t i = static_cast<std::uint8_t>(seat);
        return i < peers_.size() ? peers_[i] : none;
    }

    ClassicHostOnlineSyncState sync_state() const noexcept {
        if (!started_) {
            return ClassicHostOnlineSyncState::connecting;
        }
        const OnlineSessionPhase ph = bridge_->session().phase();
        if (ph == OnlineSessionPhase::desynced || bridge_->desync_detected()) {
            return ClassicHostOnlineSyncState::desynced;
        }
        if (ph == OnlineSessionPhase::paused_grace_reconnect || ph == OnlineSessionPhase::waiting_for_players) {
            return ClassicHostOnlineSyncState::waiting;
        }
        // Normal per-frame input waits are not "waiting"; a real stall is a full speculative lead
        // (rollback) or local inputs running 8+ frames ahead of the confirmed frame (lockstep).
        const bool rollback_mode = setup_.rollback && setup_.local_seat != OnlineSeat::spectator;
        if (rollback_mode) {
            if (bridge_->speculative_frame() >= bridge_->confirmed_frame() + setup_.speculative_lead_limit) {
                return ClassicHostOnlineSyncState::waiting;
            }
        } else if (ph == OnlineSessionPhase::paused_waiting_input &&
                   bridge_->session().next_local_input_frame() >= bridge_->session().confirmed_frame() + 8u) {
            return ClassicHostOnlineSyncState::waiting;
        }        return ClassicHostOnlineSyncState::in_sync;
    }

    // ---- CMJNLOG1 transcript ----------------------------------------------------------------
    bool serialize_transcript(std::uint8_t* out, std::size_t capacity, std::size_t& out_size) const noexcept {
        return bridge_->serialize_transcript(out, capacity, out_size);
    }
    std::vector<std::uint8_t> export_transcript() const {
        std::vector<std::uint8_t> bytes(bridge_->transcript().serialized_byte_size());
        std::size_t size = 0u;
        if (bytes.empty() || !bridge_->serialize_transcript(bytes.data(), bytes.size(), size)) {
            return {};
        }
        bytes.resize(size);
        return bytes;
    }
    bool write_transcript_file(const std::string& path, std::string& error) const {
        const std::vector<std::uint8_t> bytes = export_transcript();
        if (bytes.empty()) {
            error = "transcript export failed";
            return false;
        }
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (!f) {
            error = "cannot open transcript file for writing";
            return false;
        }
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        f.flush();
        if (!f) {
            error = "transcript write failed";
            return false;
        }
        return true;
    }
    // Replays this session's own recorded transcript against a fresh simulation (allocs == 0).
    bool verify_transcript(std::uint64_t& final_checksum64) const {
        ClassicHostOnlineSimContext fresh(rng_seed_);
        return bridge_->verify_transcript_replay(fresh.hooks(), final_checksum64);
    }
    // Verifies serialized CMJNLOG1 bytes (e.g. from --online-transcript) against a fresh simulation.
    static bool verify_transcript_bytes(const std::uint8_t* bytes, std::size_t size, std::uint32_t rng_seed,
                                        std::uint64_t& final_checksum64, std::uint32_t* out_frames = nullptr) {
        auto rec = std::make_unique<OnlineNetTranscriptRecorder>();
        if (OnlineNetTranscriptRecorder::deserialize(bytes, size, *rec) != OnlineWireStatus::ok ||
            rec->record_count() == 0u) {
            return false;
        }
        std::uint32_t max_frame = 0u;
        for (std::uint32_t i = 0u; i < rec->record_count(); ++i) {
            max_frame = std::max(max_frame, rec->record_at(i)->frame);
        }
        ClassicHostOnlineSimContext fresh(rng_seed);
        std::uint32_t frames = 0u;
        for (std::uint32_t f = rec->start_frame(); f <= max_frame; ++f) {
            const OnlineTranscriptFrameRecord* latest = nullptr;
            for (std::uint32_t i = 0u; i < rec->record_count(); ++i) {
                const OnlineTranscriptFrameRecord* r = rec->record_at(i);
                if (r != nullptr && r->frame == f) {
                    latest = r;
                }
            }
            if (latest == nullptr) {
                return false;
            }
            OnlineConfirmedFrameInputs in{};
            in.frame = latest->frame;
            in.active_seat_mask = latest->active_seat_mask;
            in.inputs = latest->inputs;
            (void)fresh.step(f, in);
            if (fresh.checksum() != latest->state_checksum64) {
                return false;
            }
            ++frames;
        }
        final_checksum64 = fresh.checksum();
        if (out_frames != nullptr) {
            *out_frames = frames;
        }
        return true;
    }

    // ---- CMJMATCH codec (late join / reconnect; allocates, never called per frame) -----------
    bool export_match_save(std::string& out) const {
        try {
            std::ostringstream oss(std::ios::binary);
            ::captain::write_match_save(oss, sim_->state().match, classic_host_online_identity());
            out = oss.str();
            return true;
        } catch (...) {
            return false;
        }
    }
    bool import_match_save(const std::string& bytes) {
        try {
            std::istringstream iss(bytes, std::ios::binary);
            const ::captain::MatchRuntimeState loaded =
                ::captain::load_match_save(iss, classic_host_online_identity());
            return sim_->adopt_match(loaded);
        } catch (...) {
            return false;
        }
    }

    // One-line adapter status (debug/telemetry; allocates).
    std::string status_json() const {
        const auto& t = sim_->telemetry();
        const auto tel = bridge_->session().telemetry();
        char buf[512];
        std::snprintf(buf, sizeof(buf),
                      "{\"seat\":%u,\"session_id\":%llu,\"room\":\"%s\",\"confirmed\":%u,\"speculative\":%u,"
                      "\"sim_frame\":%u,\"checksum64\":\"%016llx\",\"rollbacks\":%u,\"max_rollback_depth\":%u,"
                      "\"desyncs\":%u,\"snapshots\":%u,\"match_steps_unsupported\":%u,\"rtt_ms\":%u}",
                      static_cast<unsigned>(local_seat_), static_cast<unsigned long long>(session_id_),
                      room_code_.c_str(), confirmed_frame(), speculative_frame(), sim_frame(),
                      static_cast<unsigned long long>(checksum()), t.rollback_events, t.max_rollback_depth,
                      t.desync_events, t.snapshots_taken, t.match_steps_unsupported, tel.rtt_ema_ms);
        return std::string(buf);
    }

private:
    void send_join_reply(const OnlineIpEndpoint& dst, const OnlineRelayJoinResponse& r) noexcept {
        std::array<std::uint8_t, 24> pl{};
        pl[0] = r.accepted ? 1u : 0u;
        pl[1] = static_cast<std::uint8_t>(r.reject_reason);
        pl[2] = static_cast<std::uint8_t>(r.assigned_seat);
        pl[3] = static_cast<std::uint8_t>(r.lobby_state);
        pl[4] = r.active_seat_mask;
        pl[5] = r.stage_id;
        pl[6] = static_cast<std::uint8_t>(r.mode);
        detail::put_u64(pl.data() + 8u, r.session_id);
        std::memcpy(pl.data() + 16u, r.invite_code.text.data(), kOnlineInviteCodeLength);
        OnlineWireFrame wf{};
        if (encode_wire_packet(OnlinePacketType::room_join_response, 0u, OnlineSeat::host, r.session_id,
                               ++tx_sequence_, pl.data(), static_cast<std::uint16_t>(pl.size()), wf)) {
            (void)bridge_->transport_mut().send_frame_to_endpoint(dst, wf);
        }
    }

    std::unique_ptr<ClassicOnlineMatchBridge> bridge_;
    std::unique_ptr<ClassicHostOnlineSimContext> sim_;
    std::unique_ptr<OnlineRoomDirectory> room_dir_;
    OnlineRoomState room_{};
    bool room_open_ = false;
    bool started_ = false;
    OnlineSeat local_seat_ = OnlineSeat::host;
    std::uint64_t session_id_ = 0u;
    std::uint32_t rng_seed_ = 0u;
    std::uint32_t tx_sequence_ = 0u;
    std::string room_code_;
    std::array<OnlineIpEndpoint, 5> peers_{};
    OnlineRelayJoinResponse last_reply_{};
    ClassicOnlineBridgeStepResult last_result_{};
    ClassicHostOnlineMatchSetup setup_{};
};

// =================================================================================================
// 4. Trilingual AR(RTL)/EN/JA HUD
// =================================================================================================

struct ClassicHostOnlineHudView {
    bool visible = false;
    bool right_to_left = false;
    ::captain::ClassicUiSide badge_side = ::captain::ClassicUiSide::left; // mirrors for Arabic
    ClassicHostOnlineSyncState sync = ClassicHostOnlineSyncState::connecting;
    std::uint8_t seat_number = 0u; // 1..4 players, 0 = spectator
    std::uint32_t rtt_ms = 0u;
    std::uint32_t rollback_depth = 0u;
    std::wstring seat_label;     // "ONLINE P1"
    std::wstring rtt_label;      // "RTT 42 ms"
    std::wstring rollback_label; // "Rollback 2"
    std::wstring room_label;     // "Room ABC123"
    std::wstring sync_badge;     // "SYNC" / "DESYNC" / "WAIT" / "LINK"
    std::wstring compact_line;   // single logical-order line for the HUD strip
};

namespace detail {

inline std::wstring_view hud_pick(::captain::ClassicLanguage lang, std::wstring_view en, std::wstring_view ar,
                                  std::wstring_view ja) noexcept {
    switch (lang) {
        case ::captain::ClassicLanguage::arabic: return ar;
        case ::captain::ClassicLanguage::japanese: return ja;
        case ::captain::ClassicLanguage::english: break;
    }
    return en;
}

// LTR run (digits, ASCII codes) isolated with LRM so Arabic bidi never reorders them.
inline std::wstring hud_ltr(std::wstring_view text, bool rtl) {
    std::wstring out;
    if (rtl) {
        out.push_back(L'\u200E');
    }
    out.append(text);
    if (rtl) {
        out.push_back(L'\u200E');
    }
    return out;
}

inline std::wstring hud_ascii_wide(std::string_view text) {
    std::wstring out;
    out.reserve(text.size());
    for (const char c : text) {
        out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    }
    return out;
}

} // namespace detail

// Builds the compact online HUD. Strings stay in logical order; the SDL/Win32 text layers apply the
// existing Arabic shaping/bidi when drawing (digits and codes are LRM-isolated for RTL).
inline ClassicHostOnlineHudView classic_host_online_hud_view(const ClassicHostOnlineSession& session,
                                                             ::captain::ClassicLanguage lang) {
    using detail::hud_ltr;
    using detail::hud_pick;
    ClassicHostOnlineHudView v;
    const bool rtl = ::captain::is_classic_rtl(lang);
    v.visible = true;
    v.right_to_left = rtl;
    v.badge_side = ::captain::classic_rtl_layout(lang).menu_cursor_side;
    v.sync = session.sync_state();

    const OnlineSeat seat = session.local_seat();
    const std::uint8_t seat_idx = seat_to_index(seat);
    v.seat_number = seat_idx < kOnlineMaxActiveSeats ? static_cast<std::uint8_t>(seat_idx + 1u) : std::uint8_t{0u};
    v.rtt_ms = session.started() ? session.bridge().session().telemetry().rtt_ema_ms : 0u;
    v.rollback_depth = session.sim().telemetry().last_rollback_depth;

    const std::wstring_view online = hud_pick(lang, L"ONLINE", L"\u0623\u0648\u0646\u0644\u0627\u064A\u0646",
                                              L"\u30AA\u30F3\u30E9\u30A4\u30F3");
    if (v.seat_number != 0u) {
        v.seat_label = std::wstring(online) + L" " + hud_ltr(L"P" + std::to_wstring(v.seat_number), rtl);
    } else {
        v.seat_label = std::wstring(online) + L" " +
                       std::wstring(hud_pick(lang, L"SPECTATOR", L"\u0645\u0634\u0627\u0647\u062F", L"\u89B3\u6226"));
    }

    const std::wstring_view rtt_word = hud_pick(lang, L"RTT", L"\u0632\u0645\u0646 \u0627\u0644\u0627\u0633\u062A\u062C\u0627\u0628\u0629",
                                                L"\u9045\u5EF6");
    v.rtt_label = std::wstring(rtt_word) + L" " +
                  (v.rtt_ms == 0u ? hud_ltr(L"--", rtl) : hud_ltr(std::to_wstring(v.rtt_ms) + L" ms", rtl));

    const std::wstring_view rb_word = hud_pick(lang, L"Rollback", L"\u0627\u0644\u062A\u0631\u0627\u062C\u0639",
                                               L"\u30ED\u30FC\u30EB\u30D0\u30C3\u30AF");
    v.rollback_label = std::wstring(rb_word) + L" " + hud_ltr(std::to_wstring(v.rollback_depth), rtl);

    const std::wstring_view room_word = hud_pick(lang, L"Room", L"\u063A\u0631\u0641\u0629", L"\u30EB\u30FC\u30E0");
    v.room_label = std::wstring(room_word) + L" " +
                   hud_ltr(session.room_code().empty() ? std::wstring(L"------")
                                                       : detail::hud_ascii_wide(session.room_code()),
                           rtl);

    switch (v.sync) {
        case ClassicHostOnlineSyncState::in_sync:
            v.sync_badge = std::wstring(hud_pick(lang, L"SYNC", L"\u0645\u062A\u0632\u0627\u0645\u0646", L"\u540C\u671F"));
            break;
        case ClassicHostOnlineSyncState::desynced:
            v.sync_badge = std::wstring(hud_pick(lang, L"DESYNC",
                                                 L"\u063A\u064A\u0631 \u0645\u062A\u0632\u0627\u0645\u0646",
                                                 L"\u540C\u671F\u30BA\u30EC"));
            break;
        case ClassicHostOnlineSyncState::waiting:
            v.sync_badge = std::wstring(hud_pick(lang, L"WAIT", L"\u0627\u0646\u062A\u0638\u0627\u0631", L"\u5F85\u6A5F"));
            break;
        case ClassicHostOnlineSyncState::connecting:
            v.sync_badge = std::wstring(hud_pick(lang, L"LINK", L"\u0627\u062A\u0635\u0627\u0644", L"\u63A5\u7D9A"));
            break;
    }

    // Logical reading order; RTL hosts place the badge on the leading (right) side via badge_side.
    v.compact_line = v.seat_label + L"  |  " + v.rtt_label + L"  |  " + v.rollback_label + L"  |  " +
                     v.room_label + L"  |  " + v.sync_badge;
    return v;
}

} // namespace captain::host_online
