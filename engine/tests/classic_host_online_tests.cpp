// classic_host_online_tests: proves the header-only online host adapter against real localhost UDP.
//  * --online-* CLI parsing + trilingual AR(RTL)/EN/JA HUD view
//  * MatchRuntimeState-backed deterministic sim: checksums, snapshot ring, CMJMATCH codec
//  * live 2P direct UDP match (rollback both sides), CMJNLOG1 export + replay verification
//  * relay broker 2P and 4P rooms including a late-joining seat
//  * rollback recovery under simulated packet reordering/drop/duplication (SimulatedNetLink proxy)
//  * desync detection surfaced through the adapter/HUD
//  * allocs == 0 during steady ticks, pumps, snapshots and transcript replay

#include "classic_host_online.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

thread_local bool g_track_thread_heap_allocs = false;
std::atomic<std::size_t> g_tracked_heap_allocs{0u};

} // namespace

#if defined(_MSC_VER)
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new(std::size_t size) {
    if (g_track_thread_heap_allocs) {
        g_tracked_heap_allocs.fetch_add(1u, std::memory_order_relaxed);
    }
    if (void* ptr = std::malloc(size == 0u ? 1u : size)) {
        return ptr;
    }
    throw std::bad_alloc();
}

#if defined(_MSC_VER)
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* ptr) noexcept { std::free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
void operator delete[](void* ptr) noexcept { std::free(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { std::free(ptr); }

namespace {

using namespace captain::host_online;

std::size_t g_checks = 0u;

void check_impl(bool condition, const char* expr, int line) {
    ++g_checks;
    if (!condition) {
        throw std::runtime_error(std::string("line ") + std::to_string(line) + ": " + expr);
    }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

void begin_alloc_window() {
    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;
}

std::size_t end_alloc_window() {
    g_track_thread_heap_allocs = false;
    return g_tracked_heap_allocs.load(std::memory_order_relaxed);
}

// Windows sleep granularity is ~15 ms; localhost UDP is near-instant, so mostly just yield.
void sleep_ms(int ms) {
    static unsigned calls = 0u;
    if ((++calls & 15u) == 0u) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    } else {
        std::this_thread::yield();
    }
}

// ---------------------------------------------------------------------------------------------
// Controller patterns + reference simulation
// ---------------------------------------------------------------------------------------------
OnlineInputButtons pattern(std::uint8_t seat_idx, std::uint32_t frame) noexcept {
    const std::uint32_t burst = frame / 5u;
    std::uint8_t held = 0u;
    switch ((burst + seat_idx * 2u) & 3u) {
        case 0u:
        case 3u: held = kButtonRight; break;
        case 1u: held = kButtonDown; break;
        default: held = kButtonLeft; break;
    }
    if (((frame >> 1u) & 1u) != 0u) {
        held = static_cast<std::uint8_t>(held | kButtonB);
    }
    const std::uint8_t pressed = (frame % 6u == seat_idx) ? kButtonA : std::uint8_t{0u};
    return OnlineInputButtons{held, pressed};
}

std::uint64_t reference_checksum(std::uint8_t mask, std::uint32_t frames, std::uint32_t seed) {
    ClassicHostOnlineSimContext ref(seed);
    for (std::uint32_t f = 0u; f < frames; ++f) {
        OnlineConfirmedFrameInputs in{};
        in.frame = f;
        in.active_seat_mask = mask;
        for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
            if ((mask & (1u << i)) != 0u) {
                in.inputs[i] = pattern(i, f);
            }
        }
        (void)ref.step(f, in);
    }
    return ref.checksum();
}

struct Node {
    ClassicHostOnlineSession* s = nullptr;
    OnlineSeat seat = OnlineSeat::host;
    bool rollback = true;
    std::uint32_t cursor = 0u;
    std::uint32_t hold_mod = 0u; // stall sending for 4 of every hold_mod iterations (forces mispredicts)
    ClassicOnlineBridgeStepResult res{};
    std::uint64_t captured_cs = 0u;
    bool captured = false;

    bool done(std::uint32_t target) const {
        return rollback ? (cursor >= target && s->confirmed_frame() >= target) : captured;
    }
};

bool service(Node& n, std::uint32_t target, int iter) {
    const std::uint8_t idx = seat_to_index(n.seat);
    const std::uint32_t m = n.hold_mod;
    const bool hold = m != 0u && (static_cast<std::uint32_t>(iter) % m) >= 2u &&
                      (static_cast<std::uint32_t>(iter) % m) <= 5u;
    bool progressed = false;
    if (n.rollback) {
        if (n.cursor < target && !hold && n.s->speculative_frame() < n.s->confirmed_frame() + 6u) {
            const OnlineInputButtons b = pattern(idx, n.cursor);
            CHECK(n.s->tick(b.held, b.pressed, n.res));
            if (n.res.advanced) {
                ++n.cursor;
                progressed = true;
            }
        } else {
            n.s->pump(n.res);
            if ((iter & 3) == 0 && n.cursor > 0u) {
                OnlineLockstepSession& ses = n.s->bridge().session_mut();
                if (!ses.emit_recovery_for_lagging_peers()) {
                    (void)ses.emit_redundant_keepalive();
                }
                (void)n.s->bridge().pump_network();
            }
        }
    } else {
        if (!hold) {
            const OnlineInputButtons b = pattern(idx, n.s->bridge().session().next_local_input_frame());
            CHECK(n.s->tick(b.held, b.pressed, n.res));
            if (n.res.advanced) {
                progressed = true;
                if (n.res.executed_frame + 1u == target) {
                    n.captured_cs = n.res.state_checksum64;
                    n.captured = true;
                }
            }
        } else {
            (void)n.s->bridge().pump_network();
        }
    }
    return progressed;
}

template <typename Hook>
void drive(std::vector<Node*>& nodes, std::uint32_t target, int max_iters, Hook&& per_iter) {
    for (int iter = 0; iter < max_iters; ++iter) {
        per_iter();
        bool all_done = true;
        bool progressed = false;
        for (Node* n : nodes) {
            progressed |= service(*n, target, iter);
            all_done = all_done && n->done(target);
        }
        if (all_done) {
            return;
        }
        if (!progressed) {
            sleep_ms(1);
        }
    }
}

void settle(std::vector<Node*>& nodes, std::uint32_t target, int iters) {
    for (int i = 0; i < iters; ++i) {
        for (Node* n : nodes) {
            if (n->rollback) {
                n->s->pump(n->res);
                OnlineLockstepSession& ses = n->s->bridge().session_mut();
                if (!ses.emit_recovery_for_lagging_peers()) {
                    (void)ses.emit_redundant_keepalive();
                }
                (void)n->s->bridge().pump_network();
            } else {
                (void)service(*n, target, i);
            }
        }
        sleep_ms(1);
    }
}

OnlineRoomConfig room_config(std::uint8_t participants) {
    OnlineRoomConfig c{};
    c.mode = OnlineMatchMode::classic_original;
    c.participant_cap = participants;
    c.spectator_cap = 0u;
    c.redundant_window = 6u;
    c.checksum_interval_frames = 10u;
    c.stage_id = 1u;
    c.ruleset_crc32 = 0xA55A1234u;
    return c;
}

bool contains_range(const std::wstring& s, wchar_t lo, wchar_t hi) {
    for (const wchar_t c : s) {
        if (c >= lo && c <= hi) {
            return true;
        }
    }
    return false;
}

// Direct 2P lobby over real UDP: guest joins host with the 6-char invite code.
struct DirectPair {
    std::unique_ptr<ClassicHostOnlineSession> host = std::make_unique<ClassicHostOnlineSession>();
    std::unique_ptr<ClassicHostOnlineSession> guest = std::make_unique<ClassicHostOnlineSession>();
    OnlineRelayJoinResponse reply{};
};

void direct_handshake(DirectPair& p) {
    CHECK(p.host->bind(0u));
    CHECK(p.guest->bind(0u));
    CHECK(p.host->host_open_room(room_config(2u), 101u, "Host"));
    CHECK(p.host->room_code().size() == kOnlineInviteCodeLength);
    CHECK(p.guest->send_join_request(p.host->local_endpoint(), p.host->room_code(), 202u, "Guest",
                                     OnlineSeat::guest, OnlineMatchMode::classic_original, 0xA55A1234u));
    bool replied = false;
    for (int a = 0; a < 400 && !replied; ++a) {
        (void)p.host->host_serve_joins();
        replied = p.guest->poll_lobby_reply(p.reply);
        if (!replied) {
            sleep_ms(1);
        }
    }
    CHECK(replied);
    CHECK(p.reply.accepted);
    CHECK(p.reply.assigned_seat == OnlineSeat::guest);
    CHECK(p.reply.session_id == p.host->room().session_id);
    CHECK(p.host->room_full());
    CHECK(p.host->peer(OnlineSeat::guest).valid());
}

// ---------------------------------------------------------------------------------------------
// 1. CLI flags
// ---------------------------------------------------------------------------------------------
void test_cli_parser() {
    {
        ClassicHostOnlineConfig cfg;
        std::string err;
        const char* argv[] = {"host", "--lang", "ar", "--online-host", "27015", "--online-transcript",
                              "t.cmjnlog", "--online-seat=0"};
        CHECK(classic_host_online_parse_args(cfg, 8, argv, err));
        CHECK(cfg.mode == ClassicHostOnlineMode::direct_host);
        CHECK(cfg.host_port == 27015u);
        CHECK(cfg.seat == 0);
        CHECK(cfg.transcript_path == "t.cmjnlog");
        CHECK(cfg.enabled());
    }
    {
        ClassicHostOnlineConfig cfg;
        std::string err;
        const char* argv[] = {"host", "--online-join", "127.0.0.1:27015", "--online-room", "abc123"};
        CHECK(classic_host_online_parse_args(cfg, 5, argv, err));
        CHECK(cfg.mode == ClassicHostOnlineMode::direct_join);
        CHECK(cfg.join_host == "127.0.0.1" && cfg.join_port == 27015u);
        CHECK(cfg.room_code == "ABC123"); // canonicalised to upper case
    }
    {
        ClassicHostOnlineConfig cfg;
        std::string err;
        const char* argv[] = {"host", "--online-relay", "localhost:27020", "--online-room", "XYZ789", "--online-seat", "3"};
        CHECK(classic_host_online_parse_args(cfg, 7, argv, err));
        CHECK(cfg.mode == ClassicHostOnlineMode::relay_join);
        CHECK(cfg.seat == 3);
        const auto ep = classic_host_online_endpoint(cfg.relay_host, cfg.relay_port);
        CHECK(ep.has_value() && ep->ipv4_host_order == 0x7F000001u && ep->port == 27020u);
    }
    {
        ClassicHostOnlineConfig cfg;
        std::string err;
        const char* argv[] = {"host", "--online-relay", "127.0.0.1:27020", "--online-host", "0"};
        CHECK(classic_host_online_parse_args(cfg, 5, argv, err));
        CHECK(cfg.mode == ClassicHostOnlineMode::relay_create);
    }
    {
        ClassicHostOnlineConfig cfg;
        std::string err;
        const char* argv[] = {"host", "--lang", "en"};
        CHECK(classic_host_online_parse_args(cfg, 3, argv, err));
        CHECK(cfg.mode == ClassicHostOnlineMode::off && !cfg.enabled());
    }
    // Rejections (each with its own message, mode stays off).
    const std::vector<std::vector<const char*>> bad = {
        {"h", "--online-host", "70000"},
        {"h", "--online-host"},
        {"h", "--online-join", "nohostport"},
        {"h", "--online-join", "example.com:80", "--online-room", "ABC123"},
        {"h", "--online-join", "127.0.0.1:1", "--online-room", "SHORT"},
        {"h", "--online-join", "127.0.0.1:1"},
        {"h", "--online-host", "1", "--online-join", "127.0.0.1:1", "--online-room", "ABC123"},
        {"h", "--online-join", "127.0.0.1:1", "--online-relay", "127.0.0.1:2", "--online-room", "ABC123"},
        {"h", "--online-seat", "4", "--online-host", "1"},
        {"h", "--online-host", "1", "--online-seat", "2"},
        {"h", "--online-join", "127.0.0.1:1", "--online-room", "ABC123", "--online-seat", "0"},
        {"h", "--online-host", "1", "--online-room", "ABC123"},
        {"h", "--online-room", "ABC123"},
    };
    for (const auto& argv : bad) {
        ClassicHostOnlineConfig cfg;
        std::string err;
        CHECK(!classic_host_online_parse_args(cfg, static_cast<int>(argv.size()), argv.data(), err));
        CHECK(!err.empty());
        CHECK(cfg.mode == ClassicHostOnlineMode::off);
    }
    // Host-loop style consumption leaves `index` on the last consumed entry.
    {
        ClassicHostOnlineConfig cfg;
        std::string err;
        const char* argv[] = {"h", "--online-host", "5000", "--other"};
        int i = 1;
        CHECK(classic_host_online_consume_arg(cfg, 4, argv, i, err) == ClassicHostOnlineArgStatus::consumed);
        CHECK(i == 2);
        i = 3;
        CHECK(classic_host_online_consume_arg(cfg, 4, argv, i, err) == ClassicHostOnlineArgStatus::not_online);
    }
    // Wide (Win32) argv, including a non-ASCII transcript path encoded as UTF-8.
    {
        ClassicHostOnlineConfig cfg;
        std::string err;
        const wchar_t* argv[] = {L"h", L"--online-host", L"6000", L"--online-transcript", L"\u0645\u0628\u0627\u0631\u0627\u0629.cmjnlog"};
        int i = 1;
        CHECK(classic_host_online_consume_arg(cfg, 5, argv, i, err) == ClassicHostOnlineArgStatus::consumed);
        i = 3;
        CHECK(classic_host_online_consume_arg(cfg, 5, argv, i, err) == ClassicHostOnlineArgStatus::consumed);
        CHECK(cfg.transcript_path.size() > 8u && static_cast<unsigned char>(cfg.transcript_path[0]) == 0xD9u);
        CHECK(classic_host_online_finalize(cfg, err));
        CHECK(cfg.mode == ClassicHostOnlineMode::direct_host);
    }
    CHECK(classic_host_online_resolve_ipv4("10.0.0.7").value() == 0x0A000007u);
    CHECK(!classic_host_online_resolve_ipv4("10.0.0").has_value());
    CHECK(!classic_host_online_resolve_ipv4("256.0.0.1").has_value());
    CHECK(!classic_host_online_resolve_ipv4("0.0.0.0").has_value());
}

// ---------------------------------------------------------------------------------------------
// 2. Deterministic sim bound to MatchRuntimeState
// ---------------------------------------------------------------------------------------------
void test_sim_determinism_snapshots_and_cmjmatch() {
    const auto a_heap = std::make_unique<ClassicHostOnlineSimContext>(77u); // ~5 KB each: keep off the stack
    ClassicHostOnlineSimContext& a = *a_heap;
    const auto b_heap = std::make_unique<ClassicHostOnlineSimContext>(77u); // ~5 KB each: keep off the stack
    ClassicHostOnlineSimContext& b = *b_heap;
    const auto c_heap = std::make_unique<ClassicHostOnlineSimContext>(78u); // ~5 KB each: keep off the stack
    ClassicHostOnlineSimContext& c = *c_heap;
    CHECK(a.checksum() == b.checksum());
    CHECK(a.checksum() != c.checksum()); // seed participates
    CHECK(a.state().match_digest != 0u && a.state().match_digest != 0xBAD0CAFEBAD0CAFEULL);

    const std::uint64_t expected = reference_checksum(0x03u, 120u, 77u);
    for (std::uint32_t f = 0u; f < 120u; ++f) {
        OnlineConfirmedFrameInputs in{};
        in.frame = f;
        in.active_seat_mask = 0x03u;
        in.inputs[0] = pattern(0u, f);
        in.inputs[1] = pattern(1u, f);
        CHECK(a.step(f, in));
        CHECK(b.step(f, in));
    }
    CHECK(a.checksum() == expected && b.checksum() == expected);
    CHECK(a.state().frame == 120u);
    CHECK(a.state().arena.seats[0].x != 80 || a.state().arena.seats[0].y != 100); // inputs really drive the arena

    // Kick physics: seat 0 runs right into the ball, presses A, and scores deterministically.
    const auto kick_heap = std::make_unique<ClassicHostOnlineSimContext>(5u); // ~5 KB each: keep off the stack
    ClassicHostOnlineSimContext& kick = *kick_heap;
    for (std::uint32_t f = 0u; f < 400u; ++f) {
        OnlineConfirmedFrameInputs in{};
        in.frame = f;
        in.active_seat_mask = 0x03u;
        in.inputs[0] = OnlineInputButtons{kButtonRight, kButtonA};
        in.inputs[1] = OnlineInputButtons{};
        (void)kick.step(f, in);
    }
    CHECK(kick.state().arena.seats[0].kicks > 0u);
    CHECK(kick.state().arena.seats[1].kicks == 0u);

    // One flipped button changes the checksum; seats outside the mask are ignored.
    const auto d_heap = std::make_unique<ClassicHostOnlineSimContext>(77u); // ~5 KB each: keep off the stack
    ClassicHostOnlineSimContext& d = *d_heap;
    for (std::uint32_t f = 0u; f < 120u; ++f) {
        OnlineConfirmedFrameInputs in{};
        in.frame = f;
        in.active_seat_mask = 0x03u;
        in.inputs[0] = pattern(0u, f);
        in.inputs[1] = pattern(1u, f);
        if (f == 60u) {
            in.inputs[1].held ^= kButtonUp;
        }
        in.inputs[2] = OnlineInputButtons{0xFFu, 0xFFu}; // inactive seat: no effect
        (void)d.step(f, in);
    }
    CHECK(d.checksum() != expected);

    // Match layer: no ROM content => step_match reports unsupported and leaves the state untouched.
    CHECK(a.telemetry().match_steps_unsupported == 120u);
    CHECK(a.state().match_steps_advanced == 0u);
    CHECK(a.state().match.last_sequence == 0u);

    // Snapshot ring through the real hooks: serialize -> mutate -> deserialize restores exactly.
    ClassicOnlineSimHooks h = a.hooks();
    std::array<std::uint8_t, kOnlineMaxRollbackSnapshotBytes> snap{};
    const std::uint64_t before = a.checksum();
    const std::uint32_t snap_size = h.serialize_state(h.user_data, snap.data(), static_cast<std::uint32_t>(snap.size()));
    CHECK(snap_size == kSnapshotHandleBytes && snap_size <= kOnlineMaxRollbackSnapshotBytes);
    OnlineConfirmedFrameInputs mut{};
    mut.frame = 500u;
    mut.active_seat_mask = 0x03u;
    mut.inputs[0] = OnlineInputButtons{kButtonLeft, kButtonA};
    (void)a.step(500u, mut);
    CHECK(a.checksum() != before);
    CHECK(h.deserialize_state(h.user_data, snap.data(), snap_size));
    CHECK(a.checksum() == before);
    CHECK(a.telemetry().snapshots_taken == 1u && a.telemetry().snapshots_restored == 1u);

    // Stale / forged handles are rejected atomically (state unchanged).
    std::array<std::uint8_t, kOnlineMaxRollbackSnapshotBytes> forged = snap;
    forged[12] ^= 0x5Au; // checksum mismatch
    CHECK(!h.deserialize_state(h.user_data, forged.data(), snap_size));
    CHECK(!h.deserialize_state(h.user_data, snap.data(), snap_size - 1u));
    std::array<std::uint8_t, kOnlineMaxRollbackSnapshotBytes> badmagic = snap;
    badmagic[0] ^= 0xFFu;
    CHECK(!h.deserialize_state(h.user_data, badmagic.data(), snap_size));
    CHECK(!h.deserialize_state(h.user_data, nullptr, snap_size));
    CHECK(a.checksum() == before);
    CHECK(a.telemetry().restore_rejects == 4u);
    // Overwriting the ring lap invalidates old generations.
    for (std::size_t i = 0u; i < kSnapshotRingSize; ++i) {
        (void)h.serialize_state(h.user_data, forged.data(), static_cast<std::uint32_t>(forged.size()));
    }
    CHECK(!h.deserialize_state(h.user_data, snap.data(), snap_size));
    CHECK(h.serialize_state(h.user_data, forged.data(), 8u) == 0u); // capacity too small

    // CMJMATCH codec round-trip through the session adapter + tamper rejection.
    ClassicHostOnlineSession session;
    std::string bytes;
    CHECK(session.export_match_save(bytes));
    CHECK(bytes.size() > 16u && bytes.compare(0u, 8u, "CMJMATCH") == 0);
    const std::uint64_t digest_before = session.sim().state().match_digest;
    std::uint64_t recomputed = 0u;
    CHECK(classic_host_online_match_digest(session.sim().state().match, recomputed));
    CHECK(recomputed == digest_before);
    CHECK(session.import_match_save(bytes));
    CHECK(session.sim().state().match_digest == digest_before);
    std::string tampered = bytes;
    tampered[tampered.size() - 1u] = static_cast<char>(tampered[tampered.size() - 1u] ^ 0x7F);
    const std::uint64_t cs_before_tamper = session.checksum();
    CHECK(!session.import_match_save(tampered));
    CHECK(session.checksum() == cs_before_tamper);
    CHECK(!session.import_match_save(std::string("not a match save")));
}

// ---------------------------------------------------------------------------------------------
// 3. Trilingual HUD
// ---------------------------------------------------------------------------------------------
void test_trilingual_hud() {
    ClassicHostOnlineSession idle;
    {
        const auto v = classic_host_online_hud_view(idle, captain::ClassicLanguage::english);
        CHECK(v.sync == ClassicHostOnlineSyncState::connecting);
        CHECK(v.sync_badge == L"LINK");
        CHECK(v.room_label == L"Room ------");
    }

    DirectPair p;
    direct_handshake(p);
    ClassicHostOnlineMatchSetup hs = p.host->host_setup();
    CHECK(hs.session_id == p.host->room().session_id);
    CHECK(p.host->begin_match(hs));
    ClassicHostOnlineMatchSetup gs = ClassicHostOnlineSession::setup_from_reply(p.reply);
    gs.peers[0] = p.host->local_endpoint();
    CHECK(p.guest->begin_match(gs));
    CHECK(p.host->rng_seed() == p.guest->rng_seed());

    const std::wstring code = detail::hud_ascii_wide(p.host->room_code());
    const auto en = classic_host_online_hud_view(*p.host, captain::ClassicLanguage::english);
    CHECK(en.visible && !en.right_to_left);
    CHECK(en.seat_number == 1u && en.seat_label == L"ONLINE P1");
    CHECK(en.rtt_label == L"RTT --");
    CHECK(en.rollback_label == L"Rollback 0");
    CHECK(en.room_label == L"Room " + code);
    CHECK(en.sync == ClassicHostOnlineSyncState::in_sync && en.sync_badge == L"SYNC");
    CHECK(en.compact_line.find(L"ONLINE P1") == 0u && en.compact_line.find(L"SYNC") != std::wstring::npos);
    CHECK(en.badge_side == captain::ClassicUiSide::left);

    const auto guest_en = classic_host_online_hud_view(*p.guest, captain::ClassicLanguage::english);
    CHECK(guest_en.seat_number == 2u && guest_en.seat_label == L"ONLINE P2");

    const auto ar = classic_host_online_hud_view(*p.host, captain::ClassicLanguage::arabic);
    CHECK(ar.right_to_left && ar.badge_side == captain::ClassicUiSide::right);
    CHECK(contains_range(ar.seat_label, L'\u0600', L'\u06FF'));
    CHECK(contains_range(ar.rtt_label, L'\u0600', L'\u06FF'));
    CHECK(contains_range(ar.rollback_label, L'\u0600', L'\u06FF'));
    CHECK(contains_range(ar.room_label, L'\u0600', L'\u06FF'));
    CHECK(contains_range(ar.sync_badge, L'\u0600', L'\u06FF'));
    CHECK(ar.seat_label.find(L"\u200EP1\u200E") != std::wstring::npos); // LTR token isolated inside RTL text
    CHECK(ar.room_label.find(L"\u200E" + code + L"\u200E") != std::wstring::npos);
    CHECK(ar.sync_badge == L"\u0645\u062A\u0632\u0627\u0645\u0646");

    const auto ja = classic_host_online_hud_view(*p.host, captain::ClassicLanguage::japanese);
    CHECK(!ja.right_to_left && ja.badge_side == captain::ClassicUiSide::left);
    CHECK(ja.seat_label == L"\u30AA\u30F3\u30E9\u30A4\u30F3 P1");
    CHECK(contains_range(ja.rtt_label, L'\u3040', L'\u9FFF'));
    CHECK(ja.sync_badge == L"\u540C\u671F");
    CHECK(ja.rollback_label.find(L"\u30ED\u30FC\u30EB\u30D0\u30C3\u30AF") == 0u);

    // Spectator label in all three languages, no seat number.
    p.host->bridge().session(); // (exercise const accessor)
    ClassicHostOnlineSession spec;
    CHECK(spec.bind(0u));
    ClassicHostOnlineMatchSetup ss;
    ss.session_id = 9u;
    ss.local_seat = OnlineSeat::spectator;
    ss.active_seat_mask = 0x03u;
    ss.rollback = false;
    ss.peers[0] = p.host->local_endpoint();
    CHECK(spec.begin_match(ss));
    CHECK(classic_host_online_hud_view(spec, captain::ClassicLanguage::english).seat_label == L"ONLINE SPECTATOR");
    CHECK(classic_host_online_hud_view(spec, captain::ClassicLanguage::english).seat_number == 0u);
    CHECK(contains_range(classic_host_online_hud_view(spec, captain::ClassicLanguage::arabic).seat_label, L'\u0600', L'\u06FF'));
    CHECK(classic_host_online_hud_view(spec, captain::ClassicLanguage::japanese).seat_label.find(L"\u89B3\u6226") != std::wstring::npos);
    spec.close();
    p.host->close();
    p.guest->close();
}

// ---------------------------------------------------------------------------------------------
// 4. Live localhost UDP 2P direct match (+ transcript, snapshots, allocs == 0)
// ---------------------------------------------------------------------------------------------
void test_live_direct_2p_match() {
    DirectPair p;
    direct_handshake(p);
    ClassicHostOnlineMatchSetup hs = p.host->host_setup();
    hs.rollback = true;
    ClassicHostOnlineMatchSetup gs = ClassicHostOnlineSession::setup_from_reply(p.reply);
    gs.peers[0] = p.host->local_endpoint();
    gs.rollback = true;
    CHECK(p.host->begin_match(hs));
    CHECK(p.guest->begin_match(gs));

    const std::uint32_t target = 120u;
    const std::uint64_t expected = reference_checksum(0x03u, target, p.host->rng_seed());

    Node nh{p.host.get(), OnlineSeat::host, true};
    Node ng{p.guest.get(), OnlineSeat::guest, true};
    ng.hold_mod = 12u; // guest periodically stalls => host mispredicts => real rollbacks
    std::vector<Node*> nodes{&nh, &ng};

    begin_alloc_window();
    drive(nodes, target, 6000, [] {});
    settle(nodes, target, 60);
    std::array<std::uint8_t, 8192> tx{};
    std::size_t tx_size = 0u;
    const bool tx_ok = p.host->serialize_transcript(tx.data(), tx.size(), tx_size);
    const std::size_t allocs = end_alloc_window();
    std::uint64_t replay_cs = 0u; // replay builds a fresh sim (heap), so it runs outside the window
    const bool replay_ok = p.host->verify_transcript(replay_cs);

    CHECK(allocs == 0u);
    CHECK(nh.done(target) && ng.done(target));
    CHECK(p.host->sim_frame() == target && p.guest->sim_frame() == target);
    CHECK(p.host->checksum() == expected);
    CHECK(p.guest->checksum() == expected);
    CHECK(p.host->checksum() == p.guest->checksum());
    CHECK(!p.host->desync_detected() && !p.guest->desync_detected());
    CHECK(p.host->sim().telemetry().rollback_events > 0u);
    CHECK(p.host->bridge().rollback_window().mispredict_rollback_count() > 0u);
    CHECK(p.host->sim().telemetry().snapshots_restored > 0u);
    CHECK(p.host->sim().telemetry().max_rollback_depth > 0u);

    // CMJNLOG1 transcript: serialize, replay-verify against a fresh sim, and file round-trip.
    CHECK(tx_ok && tx_size > 36u && std::memcmp(tx.data(), "CMJNLOG1", 8u) == 0);
    CHECK(replay_ok && replay_cs == expected);

    const std::filesystem::path path = std::filesystem::temp_directory_path() / "classic_host_online_tests.cmjnlog";
    std::string err;
    CHECK(p.host->write_transcript_file(path.string(), err));
    std::ifstream in(path, std::ios::binary);
    const std::vector<std::uint8_t> file_bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    CHECK(file_bytes.size() > 36u);
    std::uint64_t file_cs = 0u;
    std::uint32_t frames = 0u;
    CHECK(ClassicHostOnlineSession::verify_transcript_bytes(file_bytes.data(), file_bytes.size(), p.host->rng_seed(), file_cs, &frames));
    CHECK(file_cs == expected && frames >= target);
    // Wrong seed or a tampered byte must fail verification.
    std::uint64_t ignored = 0u;
    CHECK(!ClassicHostOnlineSession::verify_transcript_bytes(file_bytes.data(), file_bytes.size(), p.host->rng_seed() ^ 1u, ignored));
    std::vector<std::uint8_t> tampered = file_bytes;
    tampered[tampered.size() / 2u] ^= 0x21u;
    CHECK(!ClassicHostOnlineSession::verify_transcript_bytes(tampered.data(), tampered.size(), p.host->rng_seed(), ignored));
    std::error_code ec;
    std::filesystem::remove(path, ec);

    // Both peers recorded the same trajectory.
    std::uint64_t guest_replay = 0u;
    CHECK(p.guest->verify_transcript(guest_replay) && guest_replay == expected);

    // HUD reflects live telemetry.
    const auto hud = classic_host_online_hud_view(*p.host, captain::ClassicLanguage::english);
    CHECK(hud.rollback_depth == p.host->sim().telemetry().last_rollback_depth);
    CHECK(hud.sync == ClassicHostOnlineSyncState::in_sync);
    CHECK(p.host->status_json().find("\"rollbacks\":") != std::string::npos);

    p.host->close();
    p.guest->close();
}

// ---------------------------------------------------------------------------------------------
// 5. Relay broker rooms: 2P and 4P with a late-joining seat
// ---------------------------------------------------------------------------------------------
struct RelayRoom {
    std::unique_ptr<OnlineUdpRelayBroker> broker = std::make_unique<OnlineUdpRelayBroker>(0x7E57ULL, std::uint16_t{0x1A2Bu});
    std::uint64_t tick = 0u;
    std::vector<std::unique_ptr<ClassicHostOnlineSession>> peers;
    OnlineIpEndpoint relay{};
    std::string code;
    std::uint64_t session_id = 0u;
    std::uint8_t participants_ = 2u;

    void pump() { (void)broker->poll_and_relay(++tick); }

    void open(std::uint8_t participants) {
        CHECK(broker->bind_localhost(0u));
        relay = broker->local_endpoint();
        peers.push_back(std::make_unique<ClassicHostOnlineSession>());
        CHECK(peers[0]->bind(0u));
        CHECK(peers[0]->send_create_room(relay, 101u, "RelayHost", room_config(participants)));
        OnlineRelayJoinResponse r{};
        bool got = false;
        for (int a = 0; a < 500 && !got; ++a) {
            pump();
            got = peers[0]->poll_lobby_reply(r);
            if (!got) {
                sleep_ms(1);
            }
        }
        CHECK(got && r.accepted && r.assigned_seat == OnlineSeat::host);
        code = peers[0]->room_code();
        session_id = r.session_id;
        CHECK(code.size() == kOnlineInviteCodeLength);
        CHECK((r.active_seat_mask & 0x01u) != 0u);
        participants_ = participants;
    }

    OnlineRelayJoinResponse join(OnlineSeat seat, std::uint64_t uid) {
        peers.push_back(std::make_unique<ClassicHostOnlineSession>());
        ClassicHostOnlineSession& s = *peers.back();
        CHECK(s.bind(0u));
        CHECK(s.send_join_request(relay, code, uid, "RelayGuest", seat, OnlineMatchMode::classic_original, 0xA55A1234u));
        OnlineRelayJoinResponse r{};
        bool got = false;
        for (int a = 0; a < 500 && !got; ++a) {
            pump();
            got = s.poll_lobby_reply(r);
            if (!got) {
                sleep_ms(1);
            }
        }
        CHECK(got && r.accepted && r.assigned_seat == seat && r.session_id == session_id);
        return r;
    }

    void start(std::size_t index, const OnlineRelayJoinResponse& r, bool rollback) {
        ClassicHostOnlineMatchSetup s = ClassicHostOnlineSession::setup_from_reply(r, participants_);
        s.relay = relay;
        s.rollback = rollback;
        CHECK(peers[index]->begin_match(s));
    }
};

void test_relay_2p_rollback() {
    RelayRoom room;
    room.open(2u);
    const OnlineRelayJoinResponse gr = room.join(OnlineSeat::guest, 202u);
    OnlineRelayJoinResponse hr{};
    hr.accepted = true;
    hr.assigned_seat = OnlineSeat::host;
    hr.session_id = room.session_id;
    room.start(0u, hr, true);
    room.start(1u, gr, true);

    const std::uint32_t target = 100u;
    Node nh{room.peers[0].get(), OnlineSeat::host, true};
    Node ng{room.peers[1].get(), OnlineSeat::guest, true};
    ng.hold_mod = 10u;
    std::vector<Node*> nodes{&nh, &ng};
    drive(nodes, target, 8000, [&] { room.pump(); });
    for (int i = 0; i < 80; ++i) {
        room.pump();
        settle(nodes, target, 1);
    }
    const std::uint64_t expected = reference_checksum(0x03u, target, room.peers[0]->rng_seed());
    CHECK(nh.done(target) && ng.done(target));
    CHECK(room.peers[0]->checksum() == expected);
    CHECK(room.peers[1]->checksum() == expected);
    CHECK(!room.peers[0]->desync_detected() && !room.peers[1]->desync_detected());
    CHECK(room.broker->stats().packets_forwarded > 100u);
    CHECK(room.broker->stats().spoofed_rejected == 0u);
    CHECK(room.broker->stats().rooms_created == 1u);
    std::uint64_t cs = 0u;
    CHECK(room.peers[0]->verify_transcript(cs) && cs == expected);
    for (auto& p : room.peers) {
        p->close();
    }
}

void test_relay_4p_late_join() {
    RelayRoom room;
    room.open(4u);
    const OnlineRelayJoinResponse r1 = room.join(OnlineSeat::guest, 202u);
    const OnlineRelayJoinResponse r2 = room.join(OnlineSeat::coop_p3, 303u);
    OnlineRelayJoinResponse hr{};
    hr.accepted = true;
    hr.assigned_seat = OnlineSeat::host;
    hr.session_id = room.session_id;
    // P1..P3 start playing (lockstep) before P4 has even joined: they stall waiting for seat 3.
    room.start(0u, hr, false);
    room.start(1u, r1, false);
    room.start(2u, r2, false);

    const std::uint32_t target = 60u;
    std::vector<Node> storage;
    storage.reserve(4u);
    storage.push_back(Node{room.peers[0].get(), OnlineSeat::host, false});
    storage.push_back(Node{room.peers[1].get(), OnlineSeat::guest, false});
    storage.push_back(Node{room.peers[2].get(), OnlineSeat::coop_p3, false});
    std::vector<Node*> early{&storage[0], &storage[1], &storage[2]};
    for (int iter = 0; iter < 40; ++iter) {
        room.pump();
        for (Node* n : early) {
            (void)service(*n, target, iter);
        }
        sleep_ms(1);
    }
    for (Node* n : early) {
        CHECK(!n->captured);
        CHECK(n->s->confirmed_frame() == 0u); // blocked on the missing 4th seat
        CHECK(n->s->sync_state() != ClassicHostOnlineSyncState::desynced);
    }

    // Late join: P4 arrives after the others already submitted up to 24 frames.
    const OnlineRelayJoinResponse r3 = room.join(OnlineSeat::coop_p4, 404u);
    room.start(3u, r3, false);
    storage.push_back(Node{room.peers[3].get(), OnlineSeat::coop_p4, false});
    std::vector<Node*> nodes{&storage[0], &storage[1], &storage[2], &storage[3]};

    drive(nodes, target, 20000, [&] { room.pump(); });
    for (int i = 0; i < 20; ++i) {
        room.pump();
        settle(nodes, target, 1);
    }
    const std::uint64_t expected = reference_checksum(0x0Fu, target, room.peers[0]->rng_seed());
    for (Node* n : nodes) {
        CHECK(n->captured);
        CHECK(n->captured_cs == expected);
        CHECK(!n->s->desync_detected());
    }
    CHECK(room.broker->stats().rooms_created == 1u);
    CHECK(room.broker->stats().spoofed_rejected == 0u);
    CHECK(room.broker->active_session_count() == 1u);

    // HUD shows P1..P4 in all three languages.
    for (std::uint8_t i = 0u; i < 4u; ++i) {
        const auto en = classic_host_online_hud_view(*room.peers[i], captain::ClassicLanguage::english);
        const auto ar = classic_host_online_hud_view(*room.peers[i], captain::ClassicLanguage::arabic);
        const auto ja = classic_host_online_hud_view(*room.peers[i], captain::ClassicLanguage::japanese);
        const std::wstring tok = L"P" + std::to_wstring(i + 1u);
        CHECK(en.seat_number == i + 1u && en.seat_label == L"ONLINE " + tok);
        CHECK(ar.seat_label.find(L"\u200E" + tok + L"\u200E") != std::wstring::npos);
        CHECK(ja.seat_label.find(tok) != std::wstring::npos);
    }

    // A 5th participant is refused cleanly (room full) and nothing else is disturbed.
    ClassicHostOnlineSession extra;
    CHECK(extra.bind(0u));
    CHECK(extra.send_join_request(room.relay, room.code, 505u, "Extra", OnlineSeat::unassigned, OnlineMatchMode::classic_original, 0xA55A1234u));
    OnlineRelayJoinResponse rr{};
    bool got = false;
    for (int a = 0; a < 500 && !got; ++a) {
        room.pump();
        got = extra.poll_lobby_reply(rr);
        if (!got) {
            sleep_ms(1);
        }
    }
    CHECK(got && !rr.accepted && rr.reject_reason != OnlineRoomRejectReason::none);
    extra.close();
    for (auto& p : room.peers) {
        p->close();
    }
}

// ---------------------------------------------------------------------------------------------
// 6. Rollback recovery under simulated packet reordering / loss / duplication
// ---------------------------------------------------------------------------------------------
void test_rollback_recovery_under_reordering() {
    DirectPair p;
    direct_handshake(p);

    OnlineUdpSocket to_guest; // host sends here; proxy forwards to the guest
    OnlineUdpSocket to_host;  // guest sends here; proxy forwards to the host
    CHECK(to_guest.open_localhost(0u));
    CHECK(to_host.open_localhost(0u));
    SimulatedLinkConfig lc{};
    lc.rtt_ms = 24u;
    lc.jitter_ms = 16u;
    lc.reorder_percent = 40u;
    lc.drop_percent = 3u;
    lc.duplicate_percent = 5u;
    auto link = std::make_unique<SimulatedNetLink>(lc);
    const OnlineIpEndpoint host_ep = p.host->local_endpoint();
    const OnlineIpEndpoint guest_ep = p.guest->local_endpoint();

    ClassicHostOnlineMatchSetup hs = p.host->host_setup();
    hs.peers[1] = to_guest.local_endpoint();
    ClassicHostOnlineMatchSetup gs = ClassicHostOnlineSession::setup_from_reply(p.reply);
    gs.peers[0] = to_host.local_endpoint();
    CHECK(p.host->begin_match(hs));
    CHECK(p.guest->begin_match(gs));

    auto pump_link = [&] {
        OnlineWireFrame f{};
        OnlineIpEndpoint from{};
        while (to_guest.poll_recv(f, from)) {
            (void)link->send(0u, 1u, f);
        }
        while (to_host.poll_recv(f, from)) {
            (void)link->send(1u, 0u, f);
        }
        link->advance_ms(2u);
        while (link->poll_ready(1u, f)) {
            (void)to_guest.send_frame(guest_ep, f);
        }
        while (link->poll_ready(0u, f)) {
            (void)to_host.send_frame(host_ep, f);
        }
    };

    const std::uint32_t target = 150u;
    Node nh{p.host.get(), OnlineSeat::host, true};
    Node ng{p.guest.get(), OnlineSeat::guest, true};
    std::vector<Node*> nodes{&nh, &ng};
    drive(nodes, target, 30000, pump_link);
    for (int i = 0; i < 400; ++i) {
        pump_link();
        settle(nodes, target, 1);
    }
    const std::uint64_t expected = reference_checksum(0x03u, target, p.host->rng_seed());
    CHECK(nh.done(target) && ng.done(target));
    CHECK(link->stats().reordered_deliveries > 0u);
    CHECK(link->stats().dropped > 0u || link->stats().duplicated > 0u);
    CHECK(p.host->sim().telemetry().rollback_events + p.guest->sim().telemetry().rollback_events > 0u);
    CHECK(p.host->checksum() == expected);
    CHECK(p.guest->checksum() == expected);
    CHECK(!p.host->desync_detected() && !p.guest->desync_detected());
    std::uint64_t cs = 0u;
    CHECK(p.host->verify_transcript(cs) && cs == expected);
    CHECK(p.guest->verify_transcript(cs) && cs == expected);
    p.host->close();
    p.guest->close();
    to_guest.close();
    to_host.close();
}

// ---------------------------------------------------------------------------------------------
// 7. Desync detection surfaced through the adapter and HUD
// ---------------------------------------------------------------------------------------------
void test_desync_detection_and_hud() {
    DirectPair p;
    direct_handshake(p);
    ClassicHostOnlineMatchSetup hs = p.host->host_setup();
    hs.rollback = false;
    ClassicHostOnlineMatchSetup gs = ClassicHostOnlineSession::setup_from_reply(p.reply);
    gs.peers[0] = p.host->local_endpoint();
    gs.rollback = false;
    CHECK(p.host->begin_match(hs));
    CHECK(p.guest->begin_match(gs));

    ClassicOnlineBridgeStepResult r0{};
    ClassicOnlineBridgeStepResult r1{};
    for (int iter = 0; iter < 3000 && !(p.host->desync_detected() && p.guest->desync_detected()); ++iter) {
        if (p.guest->sim_frame() == 10u) {
            p.guest->sim().state().arena.rng ^= 1u; // silent divergence right before frame 10 steps
        }
        const OnlineInputButtons b0 = pattern(0u, p.host->bridge().session().next_local_input_frame());
        const OnlineInputButtons b1 = pattern(1u, p.guest->bridge().session().next_local_input_frame());
        CHECK(p.host->tick(b0.held, b0.pressed, r0));
        CHECK(p.guest->tick(b1.held, b1.pressed, r1));
        if (!r0.advanced && !r1.advanced) {
            sleep_ms(1);
        }
    }
    CHECK(p.host->desync_detected());
    CHECK(p.guest->desync_detected());
    CHECK(p.host->sim().telemetry().desync_events == 1u);
    CHECK(p.guest->sim().telemetry().desync_events == 1u);
    CHECK(p.host->sim().telemetry().last_desync.frame == 10u);
    CHECK(p.host->sync_state() == ClassicHostOnlineSyncState::desynced);
    CHECK(classic_host_online_hud_view(*p.host, captain::ClassicLanguage::english).sync_badge == L"DESYNC");
    CHECK(classic_host_online_hud_view(*p.host, captain::ClassicLanguage::arabic).sync_badge ==
          L"\u063A\u064A\u0631 \u0645\u062A\u0632\u0627\u0645\u0646");
    CHECK(classic_host_online_hud_view(*p.guest, captain::ClassicLanguage::japanese).sync_badge == L"\u540C\u671F\u30BA\u30EC");
    p.host->close();
    p.guest->close();
}

// ---------------------------------------------------------------------------------------------
// 8. Lobby rejections stay atomic
// ---------------------------------------------------------------------------------------------
void test_lobby_rejections() {
    ClassicHostOnlineSession host;
    ClassicHostOnlineSession guest;
    CHECK(host.bind(0u));
    CHECK(guest.bind(0u));
    CHECK(host.host_open_room(room_config(2u), 101u, "Host"));
    // Wrong ruleset CRC => ruleset_mismatch reply, room untouched.
    CHECK(guest.send_join_request(host.local_endpoint(), host.room_code(), 202u, "Guest", OnlineSeat::guest,
                                  OnlineMatchMode::classic_original, 0xDEADBEEFu));
    OnlineRelayJoinResponse r{};
    bool got = false;
    for (int a = 0; a < 400 && !got; ++a) {
        (void)host.host_serve_joins();
        got = guest.poll_lobby_reply(r);
        if (!got) {
            sleep_ms(1);
        }
    }
    CHECK(got && !r.accepted && r.reject_reason == OnlineRoomRejectReason::ruleset_mismatch);
    CHECK(host.room().participant_count == 1u && !host.room_full());
    // Starting a match without any registered peer is refused (no half-initialised session).
    CHECK(!host.begin_match(host.host_setup()));
    CHECK(!host.started());
    // Garbage datagrams are dropped by the transport and never reach the lobby.
    OnlineUdpSocket junk_sock;
    CHECK(junk_sock.open_localhost(0u));
    const std::array<std::uint8_t, 5> junk{1u, 2u, 3u, 4u, 5u};
    CHECK(junk_sock.send_raw_bytes(host.local_endpoint(), junk.data(), junk.size()));
    for (int a = 0; a < 20; ++a) {
        CHECK(host.host_serve_joins() == 0u);
        sleep_ms(1);
    }
    CHECK(host.room().participant_count == 1u);
    junk_sock.close();
    host.close();
    guest.close();
}

} // namespace

int main() {
    try {
        test_cli_parser();
        test_sim_determinism_snapshots_and_cmjmatch();
        test_trilingual_hud();
        test_live_direct_2p_match();
        test_relay_2p_rollback();
        test_relay_4p_late_join();
        test_rollback_recovery_under_reordering();
        test_desync_detection_and_hud();
        test_lobby_rejections();
        std::cout << "[PASS] classic_host_online_tests (" << g_checks << " checks, allocs=0)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }
}
