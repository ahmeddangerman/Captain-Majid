#include "captain/classic_agy_character_assets.hpp"
#include "captain/classic_cinematic_choreography.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <new>
#include <stdexcept>
#include <string>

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

// Verify exact 1:1 alignment with classic_agy_character_assets.hpp / classic_agy_sprite_pack.hpp.
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::idle) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::idle));
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::run) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::run));
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::dribble) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::dribble));
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::shoot) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::shoot));
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::pass) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::pass));
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::tackle) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::tackle));
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::block) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::block));
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::intercept) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::intercept));
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::stunned) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::stunned));
static_assert(static_cast<std::uint8_t>(ClassicChoreoSpriteClip::celebrate) ==
              static_cast<std::uint8_t>(agy::FieldAnimation::celebrate));

static_assert(static_cast<std::uint8_t>(ClassicChoreoPortraitExpression::neutral) ==
              static_cast<std::uint8_t>(agy::PortraitExpression::neutral));
static_assert(static_cast<std::uint8_t>(ClassicChoreoPortraitExpression::determined) ==
              static_cast<std::uint8_t>(agy::PortraitExpression::determined));
static_assert(static_cast<std::uint8_t>(ClassicChoreoPortraitExpression::shocked) ==
              static_cast<std::uint8_t>(agy::PortraitExpression::shocked));
static_assert(static_cast<std::uint8_t>(ClassicChoreoPortraitExpression::shouting) ==
              static_cast<std::uint8_t>(agy::PortraitExpression::shouting));
static_assert(static_cast<std::uint8_t>(ClassicChoreoPortraitExpression::smiling) ==
              static_cast<std::uint8_t>(agy::PortraitExpression::smiling));
static_assert(static_cast<std::uint8_t>(ClassicChoreoPortraitExpression::exhausted) ==
              static_cast<std::uint8_t>(agy::PortraitExpression::exhausted));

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

ClassicChoreoCommand make_valid_cmd(
    ClassicChoreoBeatKind beat,
    ClassicChoreoMatchPhaseCategory phase) noexcept {
    ClassicChoreoCommand cmd{};
    cmd.beat_kind = beat;
    cmd.phase_category = phase;
    cmd.primary_actor_id = 10u;
    cmd.secondary_actor_id = 1u;
    cmd.primary_team_id = 0u;
    cmd.secondary_team_id = 3u;
    cmd.primary_stamina_pct = 90u;
    cmd.secondary_stamina_pct = 85u;
    cmd.special_move_id = 1u;
    cmd.flags = kClassicChoreoCmdFlagPrimaryHome | kClassicChoreoCmdFlagValidatePhaseMatch;
    cmd.target_x_px = 160.0f;
    cmd.target_y_px = 112.0f;
    cmd.velocity_x = 2.0f;
    cmd.velocity_y = -0.5f;
    cmd.intensity = 1.0f;
    return cmd;
}

void test_key_mappings_and_beat_table() {
    const std::array<std::string_view, 10> expected_clips = {{
        "idle", "run", "dribble", "shoot", "pass",
        "tackle", "block", "intercept", "stunned", "celebrate"
    }};
    for (std::size_t i = 0u; i < expected_clips.size(); ++i) {
        const auto clip = static_cast<ClassicChoreoSpriteClip>(i);
        const std::string_view key = classic_choreo_sprite_clip_key(clip);
        check(key == expected_clips[i], "sprite clip key matches sprite pack contract");
        ClassicChoreoSpriteClip parsed = ClassicChoreoSpriteClip::idle;
        check(parse_classic_choreo_sprite_clip_key(key, parsed) && parsed == clip,
              "sprite clip key round-trips cleanly");
    }

    const std::array<std::string_view, 6> expected_exprs = {{
        "neutral", "determined", "shocked", "shouting", "smiling", "exhausted"
    }};
    for (std::size_t i = 0u; i < expected_exprs.size(); ++i) {
        const auto expr = static_cast<ClassicChoreoPortraitExpression>(i);
        const std::string_view key = classic_choreo_portrait_expression_key(expr);
        check(key == expected_exprs[i], "portrait expression key matches sprite pack contract");
        ClassicChoreoPortraitExpression parsed = ClassicChoreoPortraitExpression::neutral;
        check(parse_classic_choreo_portrait_expression_key(key, parsed) && parsed == expr,
              "portrait expression key round-trips cleanly");
    }

    ClassicChoreoSpriteClip bad_clip = ClassicChoreoSpriteClip::idle;
    check(!parse_classic_choreo_sprite_clip_key("nonexistent", bad_clip),
          "unknown clip key rejected");
    ClassicChoreoPortraitExpression bad_expr = ClassicChoreoPortraitExpression::neutral;
    check(!parse_classic_choreo_portrait_expression_key("angry", bad_expr),
          "unknown expression key rejected");

    const auto& table = classic_choreo_beat_table();
    check(table.size() == kClassicChoreoBeatKindCount, "beat table covers every beat enum");
    for (std::size_t i = 0u; i < table.size(); ++i) {
        check(static_cast<std::size_t>(table[i].kind) == i,
              "beat spec index matches enum ordinal");
        check(static_cast<std::size_t>(table[i].primary_clip) < kClassicChoreoSpriteClipCount,
              "beat primary_clip in range");
        check(static_cast<std::size_t>(table[i].secondary_clip) < kClassicChoreoSpriteClipCount,
              "beat secondary_clip in range");
        check(static_cast<std::size_t>(table[i].primary_expr) < kClassicChoreoPortraitExpressionCount,
              "beat primary_expr in range");
        check(static_cast<std::size_t>(table[i].secondary_expr) < kClassicChoreoPortraitExpressionCount,
              "beat secondary_expr in range");
        if (i > 0u) {
            check(table[i].default_duration_frames >= kClassicChoreoMinDurationFrames &&
                      table[i].default_duration_frames <= kClassicChoreoMaxDurationFrames,
                  "active beat duration within valid frame bounds");
        }
    }
}

void test_dribble_stride_and_duel_clash() {
    ClassicChoreographyEngine engine;
    ClassicChoreoCommand dribble = make_valid_cmd(
        ClassicChoreoBeatKind::dribble_stride,
        ClassicChoreoMatchPhaseCategory::field_dribble);
    dribble.flags |= kClassicChoreoCmdFlagLoopStride;
    dribble.primary_stamina_pct = 20u; // exhausted threshold

    check(engine.trigger(dribble) == ClassicChoreoStatus::ok, "trigger dribble_stride succeeds");
    std::array<bool, 4> seen_phases{};
    for (int f = 0; f < 20; ++f) {
        const auto frame = engine.sample_frame();
        check(frame.active, "dribble_stride stays active while looping");
        check(classic_choreo_sprite_clip_key(frame.primary_clip) == "dribble",
              "dribble uses dribble clip");
        check(classic_choreo_portrait_expression_key(frame.primary_expr) == "exhausted",
              "low stamina dribble shows exhausted portrait");
        seen_phases[frame.stride_phase] = true;
        check(engine.advance_frame(1u) == ClassicChoreoStatus::ok, "advance dribble frame");
    }
    check(seen_phases[0] && seen_phases[1] && seen_phases[2] && seen_phases[3],
          "dribble stride cycled across all 4 stride phases");

    ClassicChoreoCommand duel = make_valid_cmd(
        ClassicChoreoBeatKind::duel_clash,
        ClassicChoreoMatchPhaseCategory::field_duel);
    check(engine.trigger(duel) == ClassicChoreoStatus::ok, "trigger duel_clash succeeds");
    bool saw_hitstop = false;
    bool saw_shouting = false;
    for (int f = 0; f < 26; ++f) {
        const auto frame = engine.sample_frame();
        if (frame.hitstop_active) {
            saw_hitstop = true;
            check(frame.flash_alpha > 0u && frame.shake_offset_x != 0,
                  "duel hitstop produces flash and shake");
        }
        if (classic_choreo_portrait_expression_key(frame.primary_expr) == "shouting") {
            saw_shouting = true;
        }
        check(engine.advance_frame(1u) == ClassicChoreoStatus::ok, "advance duel frame");
    }
    check(saw_hitstop && saw_shouting, "duel clash hit hitstop and shouting frames");
    check(!engine.sample_frame().active &&
              engine.state().sub_phase == ClassicChoreoSubPhase::complete,
          "duel clash completes cleanly");
}

void test_special_shot_chain_and_keeper_outcomes_and_net_ripple() {
    ClassicChoreographyEngine engine;

    // 1. Auto-chained special shot windup -> launch -> flight -> impact -> keeper_dive -> keeper_catch.
    ClassicChoreoCommand windup = make_valid_cmd(
        ClassicChoreoBeatKind::special_shot_windup,
        ClassicChoreoMatchPhaseCategory::shot_windup);
    windup.flags |= kClassicChoreoCmdFlagAutoChain;
    windup.velocity_x = 1.5f;
    windup.velocity_y = -0.25f;
    check(engine.trigger(windup) == ClassicChoreoStatus::ok, "trigger auto-chain windup");

    std::array<bool, kClassicChoreoBeatKindCount> visited{};
    for (int step = 0; step < 220; ++step) {
        const auto frame = engine.sample_frame();
        if (frame.active) {
            visited[static_cast<std::size_t>(frame.beat_kind)] = true;
        }
        check(engine.advance_frame(1u) == ClassicChoreoStatus::ok, "advance auto-chain");
        if (!engine.sample_frame().active &&
            engine.state().sub_phase == ClassicChoreoSubPhase::complete) {
            break;
        }
    }
    check(visited[static_cast<std::size_t>(ClassicChoreoBeatKind::special_shot_windup)], "visited windup");
    check(visited[static_cast<std::size_t>(ClassicChoreoBeatKind::special_shot_launch)], "visited launch");
    check(visited[static_cast<std::size_t>(ClassicChoreoBeatKind::special_shot_flight)], "visited flight");
    check(visited[static_cast<std::size_t>(ClassicChoreoBeatKind::special_shot_impact)], "visited impact");
    check(visited[static_cast<std::size_t>(ClassicChoreoBeatKind::keeper_dive)], "visited keeper_dive");
    check(visited[static_cast<std::size_t>(ClassicChoreoBeatKind::keeper_catch)], "visited keeper_catch");

    // 2. Explicit sequence: keeper_punch -> keeper_blow_away -> net_ripple.
    const std::array<ClassicChoreoCommand, 3> seq = {{
        make_valid_cmd(ClassicChoreoBeatKind::keeper_punch, ClassicChoreoMatchPhaseCategory::keeper_save),
        make_valid_cmd(ClassicChoreoBeatKind::keeper_blow_away, ClassicChoreoMatchPhaseCategory::keeper_save),
        make_valid_cmd(ClassicChoreoBeatKind::net_ripple, ClassicChoreoMatchPhaseCategory::goal_scored),
    }};
    check(engine.trigger_sequence(seq.data(), seq.size()) == ClassicChoreoStatus::ok,
          "trigger_sequence succeeds");

    bool saw_punch = false;
    bool saw_blow_away = false;
    bool saw_net_ripple = false;
    bool saw_nonzero_ripple_amp = false;
    bool saw_celebrate = false;
    for (int step = 0; step < 120; ++step) {
        const auto frame = engine.sample_frame();
        if (frame.beat_kind == ClassicChoreoBeatKind::keeper_punch) {
            saw_punch = true;
            check(classic_choreo_sprite_clip_key(frame.primary_clip) == "block",
                  "keeper punch uses block clip");
        } else if (frame.beat_kind == ClassicChoreoBeatKind::keeper_blow_away) {
            saw_blow_away = true;
            check(classic_choreo_sprite_clip_key(frame.primary_clip) == "stunned",
                  "keeper blow-away uses stunned clip");
        } else if (frame.beat_kind == ClassicChoreoBeatKind::net_ripple) {
            saw_net_ripple = true;
            check(frame.net_ripple_active, "net_ripple flag active");
            if (std::fabs(frame.net_ripple_amplitude) > 0.05f) {
                saw_nonzero_ripple_amp = true;
            }
            if (classic_choreo_sprite_clip_key(frame.primary_clip) == "celebrate") {
                saw_celebrate = true;
            }
        }
        check(engine.advance_frame(1u) == ClassicChoreoStatus::ok, "advance sequence");
        if (!engine.sample_frame().active) {
            break;
        }
    }
    check(saw_punch && saw_blow_away && saw_net_ripple && saw_nonzero_ripple_amp && saw_celebrate,
          "keeper punch, blow-away, net ripple, and celebration verified");
}

void test_kickoff_halftime_ft_pk_banners_and_speeds() {
    ClassicChoreographyEngine engine;
    const std::array<std::pair<ClassicChoreoBeatKind, ClassicChoreoMatchPhaseCategory>, 4> beats = {{
        {ClassicChoreoBeatKind::kickoff_beat, ClassicChoreoMatchPhaseCategory::kickoff},
        {ClassicChoreoBeatKind::halftime_beat, ClassicChoreoMatchPhaseCategory::halftime},
        {ClassicChoreoBeatKind::fulltime_beat, ClassicChoreoMatchPhaseCategory::fulltime},
        {ClassicChoreoBeatKind::pk_beat, ClassicChoreoMatchPhaseCategory::penalty_kick},
    }};
    for (const auto& entry : beats) {
        ClassicChoreoCommand cmd = make_valid_cmd(entry.first, entry.second);
        cmd.flags |= kClassicChoreoCmdFlagRtlLayout;
        check(engine.trigger(cmd) == ClassicChoreoStatus::ok, "trigger banner beat");
        const auto f0 = engine.sample_frame();
        check(f0.banner_visible && f0.rtl_layout, "banner visible and RTL preserved");
        check(engine.set_speed_mode(ClassicChoreoSpeedMode::fast_2x) == ClassicChoreoStatus::ok,
              "set 2x speed mode");
        check(engine.advance_frame(5u) == ClassicChoreoStatus::ok, "advance 5 frames at 2x");
        check(engine.sample_frame().elapsed_frames == 10u || !engine.sample_frame().active,
              "2x speed advances 2 beat frames per step");
        check(engine.set_speed_mode(ClassicChoreoSpeedMode::instant) == ClassicChoreoStatus::ok,
              "set instant speed mode");
        check(engine.advance_frame(1u) == ClassicChoreoStatus::ok, "instant finishes beat");
        check(!engine.sample_frame().active, "instant mode completes active beat in 1 tick");
        check(engine.set_speed_mode(ClassicChoreoSpeedMode::normal_1x) == ClassicChoreoStatus::ok,
              "restore 1x speed mode");
    }
}

void test_atomic_validation_and_bounds() {
    ClassicChoreographyEngine engine;
    const ClassicChoreoCommand base = make_valid_cmd(
        ClassicChoreoBeatKind::duel_clash,
        ClassicChoreoMatchPhaseCategory::field_duel);
    check(engine.trigger(base) == ClassicChoreoStatus::ok, "seed valid active beat");
    check(engine.advance_frame(4u) == ClassicChoreoStatus::ok, "advance valid active beat");

    auto assert_atomic_reject = [&](ClassicChoreoStatus expected, auto&& fn, const char* label) {
        const ClassicChoreographyState before = engine.state();
        const ClassicChoreoStatus got = fn();
        const ClassicChoreographyState after = engine.state();
        check(got == expected, label);
        check(std::memcmp(&before, &after, sizeof(ClassicChoreographyState)) == 0,
              "failed call must leave ClassicChoreographyState byte-for-byte unchanged");
    };

    {
        ClassicChoreoCommand bad = base;
        bad.beat_kind = ClassicChoreoBeatKind::none;
        assert_atomic_reject(ClassicChoreoStatus::invalid_enum,
                             [&]() { return engine.trigger(bad); },
                             "reject beat_kind=none");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.beat_kind = static_cast<ClassicChoreoBeatKind>(99u);
        assert_atomic_reject(ClassicChoreoStatus::invalid_enum,
                             [&]() { return engine.trigger(bad); },
                             "reject out-of-range beat_kind");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.phase_category = static_cast<ClassicChoreoMatchPhaseCategory>(88u);
        assert_atomic_reject(ClassicChoreoStatus::invalid_enum,
                             [&]() { return engine.trigger(bad); },
                             "reject out-of-range phase_category");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.override_primary_clip = static_cast<ClassicChoreoSpriteClip>(50u);
        assert_atomic_reject(ClassicChoreoStatus::invalid_enum,
                             [&]() { return engine.trigger(bad); },
                             "reject invalid override clip");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.override_secondary_expr = static_cast<ClassicChoreoPortraitExpression>(20u);
        assert_atomic_reject(ClassicChoreoStatus::invalid_enum,
                             [&]() { return engine.trigger(bad); },
                             "reject invalid override expression");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.primary_team_id = 34u;
        assert_atomic_reject(ClassicChoreoStatus::out_of_bounds,
                             [&]() { return engine.trigger(bad); },
                             "reject team_id >= 34");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.secondary_stamina_pct = 101u;
        assert_atomic_reject(ClassicChoreoStatus::out_of_bounds,
                             [&]() { return engine.trigger(bad); },
                             "reject stamina > 100");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.duration_override_frames = kClassicChoreoMaxDurationFrames + 1u;
        assert_atomic_reject(ClassicChoreoStatus::out_of_bounds,
                             [&]() { return engine.trigger(bad); },
                             "reject duration > max");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.target_x_px = std::numeric_limits<float>::quiet_NaN();
        assert_atomic_reject(ClassicChoreoStatus::non_finite_value,
                             [&]() { return engine.trigger(bad); },
                             "reject NaN target_x_px");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.velocity_y = std::numeric_limits<float>::infinity();
        assert_atomic_reject(ClassicChoreoStatus::non_finite_value,
                             [&]() { return engine.trigger(bad); },
                             "reject Inf velocity_y");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.target_x_px = -1.0f;
        assert_atomic_reject(ClassicChoreoStatus::out_of_bounds,
                             [&]() { return engine.trigger(bad); },
                             "reject negative target_x_px");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.target_y_px = 241.0f;
        assert_atomic_reject(ClassicChoreoStatus::out_of_bounds,
                             [&]() { return engine.trigger(bad); },
                             "reject target_y_px > 240");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.intensity = 2.5f;
        assert_atomic_reject(ClassicChoreoStatus::out_of_bounds,
                             [&]() { return engine.trigger(bad); },
                             "reject intensity > 2.0");
    }
    {
        ClassicChoreoCommand bad = base;
        bad.beat_kind = ClassicChoreoBeatKind::net_ripple;
        bad.phase_category = ClassicChoreoMatchPhaseCategory::kickoff;
        assert_atomic_reject(ClassicChoreoStatus::invalid_phase,
                             [&]() { return engine.trigger(bad); },
                             "reject mismatched phase & beat when validated");
    }
    assert_atomic_reject(ClassicChoreoStatus::out_of_bounds,
                         [&]() { return engine.advance_frame(0u); },
                         "reject advance_frame(0)");
    assert_atomic_reject(ClassicChoreoStatus::out_of_bounds,
                         [&]() { return engine.advance_frame(601u); },
                         "reject advance_frame(601)");
    assert_atomic_reject(ClassicChoreoStatus::invalid_enum,
                         [&]() { return engine.set_speed_mode(static_cast<ClassicChoreoSpeedMode>(9u)); },
                         "reject invalid speed_mode");
    assert_atomic_reject(ClassicChoreoStatus::invalid_sequence,
                         [&]() { return engine.trigger_sequence(nullptr, 1u); },
                         "reject null sequence");
    assert_atomic_reject(ClassicChoreoStatus::invalid_sequence,
                         [&]() { return engine.trigger_sequence(&base, 0u); },
                         "reject empty sequence");

    std::array<ClassicChoreoCommand, 3> bad_seq = {{base, base, base}};
    bad_seq[2].intensity = -0.1f;
    assert_atomic_reject(ClassicChoreoStatus::out_of_bounds,
                         [&]() { return engine.trigger_sequence(bad_seq.data(), bad_seq.size()); },
                         "reject sequence atomically if any element is invalid");

    // Queue capacity check.
    for (std::size_t q = 0u; q < kClassicChoreoMaxQueuedBeats; ++q) {
        check(engine.enqueue(base) == ClassicChoreoStatus::ok, "enqueue up to max capacity");
    }
    assert_atomic_reject(ClassicChoreoStatus::queue_full,
                         [&]() { return engine.enqueue(base); },
                         "reject enqueue when queue full");
}

void test_deterministic_digests_and_zero_alloc_steady_state() {
    ClassicChoreographyEngine run_a;
    ClassicChoreographyEngine run_b;

    const std::array<ClassicChoreoCommand, 5> script = {{
        make_valid_cmd(ClassicChoreoBeatKind::kickoff_beat, ClassicChoreoMatchPhaseCategory::kickoff),
        make_valid_cmd(ClassicChoreoBeatKind::dribble_stride, ClassicChoreoMatchPhaseCategory::field_dribble),
        make_valid_cmd(ClassicChoreoBeatKind::duel_clash, ClassicChoreoMatchPhaseCategory::field_duel),
        make_valid_cmd(ClassicChoreoBeatKind::special_shot_windup, ClassicChoreoMatchPhaseCategory::shot_windup),
        make_valid_cmd(ClassicChoreoBeatKind::net_ripple, ClassicChoreoMatchPhaseCategory::goal_scored),
    }};

    ScopedZeroAllocGuard zero_allocs;

    for (std::size_t iter = 0u; iter < 500u; ++iter) {
        const ClassicChoreoCommand& cmd = script[iter % script.size()];
        check(run_a.trigger(cmd) == ClassicChoreoStatus::ok, "run_a trigger");
        check(run_b.trigger(cmd) == ClassicChoreoStatus::ok, "run_b trigger");

        for (int f = 0; f < 22; ++f) {
            check(run_a.advance_frame(1u) == ClassicChoreoStatus::ok, "run_a step");
            check(run_b.advance_frame(1u) == ClassicChoreoStatus::ok, "run_b step");
            const auto fa = run_a.sample_frame();
            const auto fb = run_b.sample_frame();
            const std::uint64_t da = classic_choreography_frame_digest(fa);
            const std::uint64_t db = classic_choreography_frame_digest(fb);
            check(da == db, "frame digests match bit-for-bit across runs");
        }
        check(run_a.state_digest() == run_b.state_digest(),
              "state digests match bit-for-bit across runs");
    }

    // Verify -0.0f normalization in digest.
    ClassicChoreoCommand neg_zero_cmd = script[1];
    neg_zero_cmd.velocity_x = -0.0f;
    neg_zero_cmd.velocity_y = -0.0f;
    ClassicChoreoCommand pos_zero_cmd = script[1];
    pos_zero_cmd.velocity_x = 0.0f;
    pos_zero_cmd.velocity_y = 0.0f;
    check(run_a.trigger(neg_zero_cmd) == ClassicChoreoStatus::ok &&
              run_b.trigger(pos_zero_cmd) == ClassicChoreoStatus::ok &&
              run_a.state_digest() == run_b.state_digest(),
          "-0.0f and +0.0f normalize to identical digests");

    check(zero_allocs.count() == 0u,
          "steady-state choreography trigger/advance/sample/digest must perform 0 heap allocations");
}

} // namespace

int main() {
    test_key_mappings_and_beat_table();
    test_dribble_stride_and_duel_clash();
    test_special_shot_chain_and_keeper_outcomes_and_net_ripple();
    test_kickoff_halftime_ft_pk_banners_and_speeds();
    test_atomic_validation_and_bounds();
    test_deterministic_digests_and_zero_alloc_steady_state();

    std::cout << "[PASS] classic_cinematic_choreography_tests checks=" << g_checks
              << " allocs=" << g_tracked_heap_allocs.load(std::memory_order_relaxed)
              << "\n";
    return 0;
}
