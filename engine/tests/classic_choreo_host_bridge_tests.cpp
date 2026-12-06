#include "captain/classic_choreo_host_bridge.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <string_view>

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

void operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

namespace {

using namespace captain;

std::size_t g_checks = 0u;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

struct ScopedZeroAllocGuard {
    ScopedZeroAllocGuard() noexcept {
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
    }
    ~ScopedZeroAllocGuard() noexcept {
        g_track_thread_heap_allocs = false;
    }
    std::size_t count() const noexcept {
        return g_tracked_heap_allocs.load(std::memory_order_relaxed);
    }
};

ClassicChoreoHostSnapshot make_base_snapshot(FieldSessionPhase phase) noexcept {
    ClassicChoreoHostSnapshot s{};
    s.phase = phase;
    s.primary_actor_id = 10u;
    s.secondary_actor_id = 1u;
    s.primary_team_id = 0u;
    s.secondary_team_id = 3u;
    s.primary_stamina_pct = 90u;
    s.secondary_stamina_pct = 80u;
    s.ball_x_px = 132.0f;
    s.ball_y_px = 116.0f;
    s.ball_vx = 1.5f;
    s.ball_vy = -0.25f;
    s.intensity = 1.0f;
    return s;
}

void test_phase_transitions_and_clip_resolution() {
    auto bridge = std::make_unique<ClassicChoreoHostBridge>();

    // 1. Kickoff ceremony.
    {
        ClassicChoreoHostSnapshot s = make_base_snapshot(FieldSessionPhase::kickoff_control_pending);
        s.is_ceremony_active = true;
        s.ceremony = ClassicChoreoCeremonyKind::kickoff_whistle;
        check(bridge->sync_snapshot(s) == ClassicChoreoStatus::ok, "sync kickoff ceremony");
        const auto clips = bridge->resolve_presentation();
        check(clips.active && clips.banner_visible &&
                  clips.banner_kind == ClassicChoreoBannerKind::kickoff &&
                  clips.primary_clip_key() == "idle" &&
                  clips.primary_expr_key() == "determined",
              "kickoff ceremony resolves idle/determined and kickoff banner");
        check(bridge->step_frame(10u) == ClassicChoreoStatus::ok, "step kickoff");
    }

    // 2. Field dribble.
    {
        ClassicChoreoHostSnapshot s = make_base_snapshot(FieldSessionPhase::player_control);
        check(bridge->sync_snapshot(s) == ClassicChoreoStatus::ok, "sync field dribble");
        const auto clips = bridge->resolve_presentation();
        check(clips.active && clips.beat_kind == ClassicChoreoBeatKind::dribble_stride &&
                  clips.primary_clip_key() == "dribble" &&
                  clips.secondary_clip_key() == "run",
              "field dribble resolves dribble/run clips");
    }

    // 3. Duel clash.
    {
        ClassicChoreoHostSnapshot s = make_base_snapshot(FieldSessionPhase::field_contact_pending);
        check(bridge->sync_snapshot(s) == ClassicChoreoStatus::ok, "sync field duel");
        check(bridge->step_frame(11u) == ClassicChoreoStatus::ok, "advance duel to hitstop");
        const auto clips = bridge->resolve_presentation();
        check(clips.beat_kind == ClassicChoreoBeatKind::duel_clash &&
                  clips.hitstop_active &&
                  clips.secondary_clip_key() == "tackle" &&
                  clips.primary_expr_key() == "shouting",
              "duel hitstop resolves tackle and shouting");
    }

    // 4. Special shot windup -> keeper blow-away -> net ripple.
    {
        ClassicChoreoHostSnapshot s = make_base_snapshot(FieldSessionPhase::special_callback);
        s.has_special_move = true;
        s.shot_archetype = ClassicChoreoShotArchetype::fire;
        s.keeper_reaction = ClassicChoreoKeeperReaction::blow_away_net;
        check(bridge->sync_snapshot(s) == ClassicChoreoStatus::ok, "sync fire shot director");
        bool saw_shoot = false;
        bool saw_stunned = false;
        bool saw_celebrate = false;
        bool saw_shocked = false;
        for (int i = 0; i < 160; ++i) {
            const auto clips = bridge->resolve_presentation();
            if (clips.primary_clip_key() == "shoot") saw_shoot = true;
            if (clips.primary_clip_key() == "stunned") saw_stunned = true;
            if (clips.primary_clip_key() == "celebrate") saw_celebrate = true;
            if (clips.primary_expr_key() == "shocked" || clips.secondary_expr_key() == "shocked") {
                saw_shocked = true;
            }
            check(bridge->step_frame(1u) == ClassicChoreoStatus::ok, "step special shot chain");
            if (!bridge->resolve_presentation().active) {
                break;
            }
        }
        check(saw_shoot && saw_stunned && saw_celebrate && saw_shocked,
              "fire shot + blow_away_net chain exercises shoot/stunned/celebrate/shocked");
    }

    // 5. Keeper catch & Halftime & Fulltime & PK shootout.
    {
        ClassicChoreoHostSnapshot k = make_base_snapshot(FieldSessionPhase::keeper_interaction);
        k.is_keeper_interaction = true;
        k.keeper_reaction = ClassicChoreoKeeperReaction::catch_clean;
        check(bridge->sync_snapshot(k) == ClassicChoreoStatus::ok, "sync keeper catch");
        check(bridge->resolve_presentation().primary_clip_key() == "intercept",
              "keeper catch resolves intercept clip");

        ClassicChoreoHostSnapshot ht = make_base_snapshot(FieldSessionPhase::period_end);
        ht.primary_stamina_pct = 30u;
        check(bridge->sync_snapshot(ht) == ClassicChoreoStatus::ok, "sync halftime");
        check(bridge->resolve_presentation().banner_kind == ClassicChoreoBannerKind::halftime &&
                  bridge->resolve_presentation().primary_expr_key() == "exhausted",
              "low-stamina halftime resolves exhausted expression");

        ClassicChoreoHostSnapshot ft = make_base_snapshot(FieldSessionPhase::match_result_pending);
        check(bridge->sync_snapshot(ft) == ClassicChoreoStatus::ok, "sync fulltime");
        check(bridge->resolve_presentation().banner_kind == ClassicChoreoBannerKind::fulltime &&
                  bridge->resolve_presentation().primary_expr_key() == "smiling",
              "fulltime resolves smiling expression");

        ClassicChoreoHostSnapshot pk = make_base_snapshot(FieldSessionPhase::penalty_shootout_pending);
        pk.is_pk_active = true;
        pk.pk_outcome = ClassicChoreoPkOutcome::post_miss;
        pk.rtl_layout = true;
        check(bridge->sync_snapshot(pk) == ClassicChoreoStatus::ok, "sync PK post_miss");
        const auto framing = bridge->resolve_cutin_framing();
        check(framing.rtl_mirrored, "PK framing preserves RTL mirror");
    }
}

void test_atomic_invalid_snapshot_and_seek_rejection() {
    auto bridge = std::make_unique<ClassicChoreoHostBridge>();
    const ClassicChoreoHostSnapshot valid = make_base_snapshot(FieldSessionPhase::player_control);
    check(bridge->sync_snapshot(valid) == ClassicChoreoStatus::ok, "seed valid bridge state");
    check(bridge->step_frame(5u) == ClassicChoreoStatus::ok, "step bridge state");

    auto assert_atomic_unchanged = [&](ClassicChoreoStatus expected, auto&& fn, const char* msg) {
        const auto before = std::make_unique<ClassicChoreoHostBridge>(*bridge);
        const ClassicChoreoStatus got = fn();
        check(got == expected, msg);
        check(std::memcmp(before.get(), bridge.get(), sizeof(ClassicChoreoHostBridge)) == 0,
              "rejected operation must leave ClassicChoreoHostBridge byte-for-byte unchanged");
    };

    {
        ClassicChoreoHostSnapshot bad = valid;
        bad.phase = static_cast<FieldSessionPhase>(999u);
        assert_atomic_unchanged(ClassicChoreoStatus::invalid_phase,
                                [&]() { return bridge->sync_snapshot(bad); },
                                "reject unknown FieldSessionPhase");
    }
    {
        ClassicChoreoHostSnapshot bad = valid;
        bad.shot_archetype = static_cast<ClassicChoreoShotArchetype>(44u);
        assert_atomic_unchanged(ClassicChoreoStatus::invalid_enum,
                                [&]() { return bridge->sync_snapshot(bad); },
                                "reject invalid shot_archetype");
    }
    {
        ClassicChoreoHostSnapshot bad = valid;
        bad.primary_team_id = 34u;
        assert_atomic_unchanged(ClassicChoreoStatus::out_of_bounds,
                                [&]() { return bridge->sync_snapshot(bad); },
                                "reject primary_team_id >= 34");
    }
    {
        ClassicChoreoHostSnapshot bad = valid;
        bad.kick_direction = 3u;
        assert_atomic_unchanged(ClassicChoreoStatus::out_of_bounds,
                                [&]() { return bridge->sync_snapshot(bad); },
                                "reject kick_direction > 2");
    }
    {
        ClassicChoreoHostSnapshot bad = valid;
        bad.ball_x_px = std::numeric_limits<float>::quiet_NaN();
        assert_atomic_unchanged(ClassicChoreoStatus::non_finite_value,
                                [&]() { return bridge->sync_snapshot(bad); },
                                "reject NaN ball_x_px");
    }
    {
        ClassicChoreoHostSnapshot bad = valid;
        bad.ball_y_px = 300.0f;
        assert_atomic_unchanged(ClassicChoreoStatus::out_of_bounds,
                                [&]() { return bridge->sync_snapshot(bad); },
                                "reject out-of-bounds ball_y_px");
    }
    assert_atomic_unchanged(ClassicChoreoStatus::out_of_bounds,
                            [&]() { return bridge->step_frame(0u); },
                            "reject step_frame(0)");
    assert_atomic_unchanged(ClassicChoreoStatus::invalid_enum,
                            [&]() { return bridge->set_speed_mode(static_cast<ClassicChoreoSpeedMode>(9u)); },
                            "reject invalid speed_mode");
    assert_atomic_unchanged(ClassicChoreoStatus::out_of_bounds,
                            [&]() { return bridge->seek_replay_frame(500u); },
                            "reject out-of-bounds seek_replay_frame");
}

void test_replay_seek_determinism_and_zero_alloc_steady_state() {
    auto bridge = std::make_unique<ClassicChoreoHostBridge>();
    std::array<std::uint64_t, 96> digests{};

    ScopedZeroAllocGuard zero_allocs;

    const ClassicChoreoHostSnapshot s0 = make_base_snapshot(FieldSessionPhase::player_control);
    check(bridge->sync_snapshot(s0) == ClassicChoreoStatus::ok, "sync dribble");
    digests[0] = bridge->state_digest();

    for (std::uint32_t t = 1u; t <= 30u; ++t) {
        check(bridge->step_frame(1u) == ClassicChoreoStatus::ok, "step phase 1");
        if (t == 20u) {
            ClassicChoreoHostSnapshot duel = make_base_snapshot(FieldSessionPhase::field_contact_pending);
            check(bridge->sync_snapshot(duel) == ClassicChoreoStatus::ok, "sync duel transition");
        }
        digests[t] = bridge->state_digest();
    }

    for (std::uint32_t t = 31u; t <= 90u; ++t) {
        check(bridge->step_frame(1u) == ClassicChoreoStatus::ok, "step phase 2");
        if (t == 40u) {
            ClassicChoreoHostSnapshot shot = make_base_snapshot(FieldSessionPhase::special_callback);
            shot.has_special_move = true;
            shot.shot_archetype = ClassicChoreoShotArchetype::tiger;
            shot.keeper_reaction = ClassicChoreoKeeperReaction::punch_rebound;
            check(bridge->sync_snapshot(shot) == ClassicChoreoStatus::ok, "sync tiger shot");
        } else if (t == 65u) {
            check(bridge->set_speed_mode(ClassicChoreoSpeedMode::fast_2x) == ClassicChoreoStatus::ok,
                  "set 2x speed");
        }
        digests[t] = bridge->state_digest();
    }

    // Deterministic backward & forward seek across every tick!
    for (int t = 90; t >= 0; --t) {
        check(bridge->seek_replay_frame(static_cast<std::uint32_t>(t)) == ClassicChoreoStatus::ok,
              "backward seek_replay_frame succeeds");
        check(bridge->state_digest() == digests[static_cast<std::size_t>(t)],
              "backward seek digest matches live tick bit-identically");
    }
    for (std::uint32_t t = 0u; t <= 90u; t += 5u) {
        check(bridge->seek_replay_frame(t) == ClassicChoreoStatus::ok,
              "forward seek_replay_frame succeeds");
        check(bridge->state_digest() == digests[t],
              "forward seek digest matches live tick bit-identically");
        const auto clips = bridge->resolve_presentation();
        check(!clips.primary_clip_key().empty() && !clips.primary_expr_key().empty(),
              "resolved clip and expression keys non-empty");
    }

    check(zero_allocs.count() == 0u,
          "steady host bridge sync, step, presentation resolve, and replay seek perform 0 allocs");
}

} // namespace

int main() {
    try {
        test_phase_transitions_and_clip_resolution();
        test_atomic_invalid_snapshot_and_seek_rejection();
        test_replay_seek_determinism_and_zero_alloc_steady_state();

        std::cout << "[PASS] classic_choreo_host_bridge_tests checks=" << g_checks
                  << " allocs=" << g_tracked_heap_allocs.load(std::memory_order_relaxed)
                  << "\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "[FAIL] " << e.what() << "\n";
        return 1;
    }
}
