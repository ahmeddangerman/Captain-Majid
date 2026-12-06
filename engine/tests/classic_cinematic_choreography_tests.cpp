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

void test_shot_archetypes_and_keeper_reaction_director() {
    const std::array<std::string_view, kClassicChoreoShotArchetypeCount> expected_shots = {{
        "ordinary", "drive", "tiger", "falcon", "fire",
        "twin", "skylab", "cyclone", "overhead", "volley"
    }};
    const auto& shot_table = classic_choreo_shot_archetype_table();
    for (std::size_t i = 0u; i < expected_shots.size(); ++i) {
        const auto arch = static_cast<ClassicChoreoShotArchetype>(i);
        check(shot_table[i].archetype == arch, "shot archetype ordinal matches table");
        const std::string_view name = classic_choreo_shot_archetype_name(arch);
        check(name == expected_shots[i], "shot archetype name matches");
        ClassicChoreoShotArchetype parsed = ClassicChoreoShotArchetype::ordinary;
        check(parse_classic_choreo_shot_archetype(name, parsed) && parsed == arch,
              "shot archetype name round-trips");
        check(shot_table[i].windup_frames > 0u &&
                  shot_table[i].launch_frames > 0u &&
                  shot_table[i].flight_frames > 0u,
              "shot archetype durations positive");
    }

    const std::array<std::string_view, kClassicChoreoKeeperReactionCount> expected_reactions = {{
        "catch", "punch_rebound", "blow_away_net", "post_ricochet", "stunned_recovery"
    }};
    for (std::size_t i = 0u; i < expected_reactions.size(); ++i) {
        const auto react = static_cast<ClassicChoreoKeeperReaction>(i);
        const std::string_view name = classic_choreo_keeper_reaction_name(react);
        check(name == expected_reactions[i], "keeper reaction name matches");
        ClassicChoreoKeeperReaction parsed = ClassicChoreoKeeperReaction::catch_clean;
        check(parse_classic_choreo_keeper_reaction(name, parsed) && parsed == react,
              "keeper reaction name round-trips");
    }

    // Exercise every (shot archetype x keeper reaction) combination zero-alloc!
    ClassicChoreographyEngine engine;
    ClassicChoreoDirectorPlan ltr_plan{};
    ClassicChoreoDirectorPlan rtl_plan{};
    {
        ScopedZeroAllocGuard zero_allocs;
        for (std::size_t s = 0u; s < kClassicChoreoShotArchetypeCount; ++s) {
            for (std::size_t r = 0u; r < kClassicChoreoKeeperReactionCount; ++r) {
                ClassicChoreoDirectorInput input{};
                input.shot_archetype = static_cast<ClassicChoreoShotArchetype>(s);
                input.keeper_reaction = static_cast<ClassicChoreoKeeperReaction>(r);
                input.attacker_actor_id = 10u;
                input.defender_actor_id = 1u;
                input.origin_x_px = 136.0f;
                input.origin_y_px = 112.0f;
                input.velocity_x = 1.6f;
                input.velocity_y = -0.2f;
                input.intensity = 1.0f;

                ClassicChoreoDirectorPlan plan_a{};
                ClassicChoreoDirectorPlan plan_b{};
                check(classic_choreo_build_director_plan(input, plan_a) == ClassicChoreoStatus::ok,
                      "build director plan succeeds");
                check(classic_choreo_build_director_plan(input, plan_b) == ClassicChoreoStatus::ok,
                      "repeat build director plan succeeds");
                check(classic_choreography_director_plan_digest(plan_a) ==
                          classic_choreography_director_plan_digest(plan_b),
                      "director plan digest deterministic");
                check(plan_a.command_count == 5u, "full shot + keeper chain has 5 beats");

                check(engine.trigger(plan_a.commands[0]) == ClassicChoreoStatus::ok,
                      "sanity trigger");
                check(classic_choreo_trigger_director(
                          const_cast<ClassicChoreographyState&>(engine.state()),
                          input) == ClassicChoreoStatus::ok,
                      "trigger_director succeeds zero-alloc");

                bool saw_goal_net = false;
                bool saw_punch = false;
                bool saw_catch = false;
                bool saw_impact = false;
                for (int tick = 0; tick < 180; ++tick) {
                    const auto frame = engine.sample_frame();
                    const auto framing = classic_choreo_resolve_cutin_framing(
                        engine.state(),
                        input.shot_archetype);
                    check(framing.attacker_anchor_x >= 0.0f && framing.attacker_anchor_x <= 1.0f &&
                              framing.defender_anchor_x >= 0.0f && framing.defender_anchor_x <= 1.0f,
                          "cut-in framing anchors stay normalized [0,1]");
                    if (frame.beat_kind == ClassicChoreoBeatKind::net_ripple) {
                        saw_goal_net = true;
                    } else if (frame.beat_kind == ClassicChoreoBeatKind::keeper_punch) {
                        saw_punch = true;
                    } else if (frame.beat_kind == ClassicChoreoBeatKind::keeper_catch) {
                        saw_catch = true;
                    } else if (frame.beat_kind == ClassicChoreoBeatKind::special_shot_impact) {
                        saw_impact = true;
                    }
                    check(engine.advance_frame(1u) == ClassicChoreoStatus::ok, "advance director");
                    if (!engine.sample_frame().active &&
                        engine.state().sub_phase == ClassicChoreoSubPhase::complete) {
                        break;
                    }
                }
                if (input.keeper_reaction == ClassicChoreoKeeperReaction::blow_away_net) {
                    check(saw_goal_net, "blow_away_net reaches net_ripple");
                } else if (input.keeper_reaction == ClassicChoreoKeeperReaction::punch_rebound) {
                    check(saw_punch, "punch_rebound reaches keeper_punch");
                } else if (input.keeper_reaction == ClassicChoreoKeeperReaction::catch_clean) {
                    check(saw_catch, "catch_clean reaches keeper_catch");
                } else if (input.keeper_reaction == ClassicChoreoKeeperReaction::post_ricochet) {
                    check(saw_impact, "post_ricochet reaches special_shot_impact");
                } else if (input.keeper_reaction == ClassicChoreoKeeperReaction::stunned_recovery) {
                    check(saw_catch, "stunned_recovery completes into keeper_catch recovery");
                }
            }
        }

        // Verify RTL mirroring and skip-windup / no-keeper flags.
        ClassicChoreoDirectorInput ltr_in{};
        ltr_in.shot_archetype = ClassicChoreoShotArchetype::skylab;
        ltr_in.keeper_reaction = ClassicChoreoKeeperReaction::punch_rebound;
        ltr_in.flags = kClassicChoreoCmdFlagPrimaryHome | kClassicChoreoDirectorFlagSkipWindup;
        check(classic_choreo_build_director_plan(ltr_in, ltr_plan) == ClassicChoreoStatus::ok,
              "build skip-windup no-keeper plan");
        check(ltr_plan.command_count == 3u, "skip-windup no-keeper plan has 3 beats");

        ClassicChoreoDirectorInput rtl_in = ltr_in;
        rtl_in.flags |= kClassicChoreoCmdFlagRtlLayout | kClassicChoreoCmdFlagPrimaryFacingLeft;
        check(classic_choreo_build_director_plan(rtl_in, rtl_plan) == ClassicChoreoStatus::ok,
              "build RTL plan");
        check(rtl_plan.initial_framing.rtl_mirrored && !ltr_plan.initial_framing.rtl_mirrored,
              "RTL mirrored flag set properly");
        check(std::fabs((ltr_plan.initial_framing.attacker_anchor_x +
                         rtl_plan.initial_framing.attacker_anchor_x) - 1.0f) < 1e-5f,
              "RTL mirrors attacker anchor cleanly across x=0.5");
        check(ltr_plan.initial_framing.parallax_scroll_speed > 0.0f &&
                  rtl_plan.initial_framing.parallax_scroll_speed < 0.0f,
              "facing left reverses parallax scroll speed");

        // Verify zero-alloc JSON export into caller buffer.
        std::array<char, 4096> json_buf{};
        std::size_t json_len = 0u;
        check(try_export_choreography_script_json(
                  rtl_plan, json_buf.data(), json_buf.size(), json_len) &&
                  json_len > 0u,
              "try_export_choreography_script_json succeeds zero-alloc");

        std::array<char, 16> tiny_buf{};
        std::size_t needed_len = 0u;
        check(!try_export_choreography_script_json(
                  rtl_plan, tiny_buf.data(), tiny_buf.size(), needed_len) &&
                  needed_len == json_len,
              "small buffer reports required length without overflow");

        // Atomic validation on director plan & apply.
        ClassicChoreoDirectorInput bad_in = ltr_in;
        bad_in.origin_x_px = std::numeric_limits<float>::quiet_NaN();
        const ClassicChoreoDirectorPlan snapshot_plan = rtl_plan;
        ClassicChoreoDirectorPlan mut_plan = rtl_plan;
        check(classic_choreo_build_director_plan(bad_in, mut_plan) ==
                  ClassicChoreoStatus::non_finite_value,
              "invalid director input rejected");
        check(std::memcmp(&snapshot_plan, &mut_plan, sizeof(ClassicChoreoDirectorPlan)) == 0,
              "failed build_director_plan leaves out_plan byte-for-byte unchanged");

        check(zero_allocs.count() == 0u,
              "director build/trigger/framing/advance/try_export_json perform 0 heap allocations");
    }

    // Convenience std::string JSON export verification (outside zero-alloc guard).
    const std::string json_str = export_choreography_script_json(ltr_plan);
    check(json_str.find("\"schema_version\":1") != std::string::npos &&
              json_str.find("\"shot_archetype\":\"skylab\"") != std::string::npos &&
              json_str.find("\"keeper_reaction\":\"punch_rebound\"") != std::string::npos &&
              json_str.find("\"beats\":[") != std::string::npos,
          "export_choreography_script_json emits expected deterministic schema");
}

void test_pk_ceremony_curves_and_replay_seek() {
    check(std::string_view(classic_choreo_pk_step_name(ClassicChoreoPkStep::pk_runup)) == "pk_runup" &&
              std::string_view(classic_choreo_pk_step_name(ClassicChoreoPkStep::pk_kick)) == "pk_kick" &&
              std::string_view(classic_choreo_pk_step_name(ClassicChoreoPkStep::pk_keeper_dive)) == "pk_keeper_dive" &&
              std::string_view(classic_choreo_pk_step_name(ClassicChoreoPkStep::pk_goal_celebration)) == "pk_goal_celebration" &&
              std::string_view(classic_choreo_pk_step_name(ClassicChoreoPkStep::pk_save_relief)) == "pk_save_relief",
          "PK step names match");
    check(std::string_view(classic_choreo_pk_outcome_name(ClassicChoreoPkOutcome::goal_scored)) == "goal_scored" &&
              std::string_view(classic_choreo_pk_outcome_name(ClassicChoreoPkOutcome::keeper_save)) == "keeper_save" &&
              std::string_view(classic_choreo_pk_outcome_name(ClassicChoreoPkOutcome::post_miss)) == "post_miss",
          "PK outcome names match");
    check(std::string_view(classic_choreo_ceremony_kind_name(ClassicChoreoCeremonyKind::kickoff_whistle)) == "kickoff_whistle" &&
              std::string_view(classic_choreo_ceremony_kind_name(ClassicChoreoCeremonyKind::halftime_whistle)) == "halftime_whistle" &&
              std::string_view(classic_choreo_ceremony_kind_name(ClassicChoreoCeremonyKind::extra_time_banner)) == "extra_time_banner" &&
              std::string_view(classic_choreo_ceremony_kind_name(ClassicChoreoCeremonyKind::trophy_lift)) == "trophy_lift",
          "ceremony kind names match");

    ScopedZeroAllocGuard zero_allocs;

    // 1. PK shootout chains + net-ripple & post-clang curves.
    const std::array<ClassicChoreoPkOutcome, 3> outcomes = {{
        ClassicChoreoPkOutcome::goal_scored,
        ClassicChoreoPkOutcome::keeper_save,
        ClassicChoreoPkOutcome::post_miss,
    }};
    for (const auto outcome : outcomes) {
        ClassicChoreoPkInput pk_in{};
        pk_in.outcome = outcome;
        pk_in.shot_archetype = ClassicChoreoShotArchetype::drive;
        pk_in.kicker_actor_id = 10u;
        pk_in.keeper_actor_id = 1u;
        pk_in.kick_direction = 2u;
        pk_in.keeper_direction = 0u;
        pk_in.intensity = 1.2f;

        ClassicChoreoDirectorPlan pk_plan{};
        check(classic_choreo_build_pk_plan(pk_in, pk_plan) == ClassicChoreoStatus::ok,
              "build_pk_plan succeeds");
        check(pk_plan.command_count == 4u, "PK plan has 4 chained steps");

        ClassicChoreographyState st{};
        classic_choreo_reset(st);
        check(classic_choreo_apply_director_plan(st, pk_plan) == ClassicChoreoStatus::ok,
              "apply PK plan");

        bool saw_net = false;
        bool saw_post = false;
        bool saw_catch = false;
        for (int f = 0; f < 130; ++f) {
            const auto curve = classic_choreo_evaluate_net_and_post_curve(st);
            check(curve.net_ripple_norm >= 0.0f && curve.net_ripple_norm <= 1.0f &&
                      curve.net_wave_signed >= -1.0f && curve.net_wave_signed <= 1.0f &&
                      curve.post_clang_disp_x >= -1.0f && curve.post_clang_disp_x <= 1.0f &&
                      curve.post_clang_disp_y >= -1.0f && curve.post_clang_disp_y <= 1.0f &&
                      curve.zone_phase < 8u && curve.vibration_cycle < 8u,
                  "net/post curves remain normalized within bounds");
            if (curve.net_active && curve.net_ripple_norm > 0.01f) {
                saw_net = true;
            }
            if (curve.post_clang_active &&
                (std::fabs(curve.post_clang_disp_x) > 0.01f ||
                 std::fabs(curve.post_clang_disp_y) > 0.01f)) {
                saw_post = true;
            }
            if (st.active_beat == ClassicChoreoBeatKind::keeper_catch) {
                saw_catch = true;
            }
            check(classic_choreo_advance_frame(st, 1u) == ClassicChoreoStatus::ok,
                  "advance PK frame");
            if (st.active_beat == ClassicChoreoBeatKind::none) {
                break;
            }
        }
        if (outcome == ClassicChoreoPkOutcome::goal_scored) {
            check(saw_net, "PK goal_scored exercises normalized net_ripple wave");
        } else if (outcome == ClassicChoreoPkOutcome::post_miss) {
            check(saw_post && saw_catch, "PK post_miss exercises post_clang curve and save relief");
        } else {
            check(saw_catch, "PK keeper_save reaches pk_save_relief");
        }
    }

    // 2. Match-boundary ceremony chains.
    const std::array<ClassicChoreoCeremonyKind, 4> ceremonies = {{
        ClassicChoreoCeremonyKind::kickoff_whistle,
        ClassicChoreoCeremonyKind::halftime_whistle,
        ClassicChoreoCeremonyKind::extra_time_banner,
        ClassicChoreoCeremonyKind::trophy_lift,
    }};
    for (const auto cer : ceremonies) {
        ClassicChoreoCeremonyInput c_in{};
        c_in.ceremony = cer;
        c_in.home_stamina_pct = 35u;
        ClassicChoreoDirectorPlan c_plan{};
        check(classic_choreo_build_ceremony_plan(c_in, c_plan) == ClassicChoreoStatus::ok,
              "build_ceremony_plan succeeds");
        check(c_plan.command_count >= 1u, "ceremony plan non-empty");
    }

    // Atomic validation for PK & ceremony builders.
    {
        ClassicChoreoDirectorPlan guard_plan{};
        ClassicChoreoPkInput bad_pk{};
        bad_pk.kick_direction = 3u;
        const ClassicChoreoDirectorPlan before = guard_plan;
        check(classic_choreo_build_pk_plan(bad_pk, guard_plan) == ClassicChoreoStatus::out_of_bounds,
              "reject invalid PK kick_direction");
        check(std::memcmp(&before, &guard_plan, sizeof(ClassicChoreoDirectorPlan)) == 0,
              "failed PK plan leaves out_plan unchanged");

        ClassicChoreoCeremonyInput bad_cer{};
        bad_cer.ceremony = static_cast<ClassicChoreoCeremonyKind>(9u);
        check(classic_choreo_build_ceremony_plan(bad_cer, guard_plan) == ClassicChoreoStatus::invalid_enum,
              "reject invalid ceremony enum");
        check(std::memcmp(&before, &guard_plan, sizeof(ClassicChoreoDirectorPlan)) == 0,
              "failed ceremony plan leaves out_plan unchanged");
    }

    // 3. Keyframed Beat History Ring & bit-identical Forward/Backward Seek.
    ClassicChoreographyState state{};
    classic_choreo_reset(state);
    ClassicChoreoHistoryRing ring{};
    classic_choreo_history_init(ring, state);

    std::array<std::uint64_t, 128> expected_digests{};

    ClassicChoreoCeremonyInput ko{};
    ko.ceremony = ClassicChoreoCeremonyKind::kickoff_whistle;
    ClassicChoreoDirectorPlan ko_plan{};
    check(classic_choreo_build_ceremony_plan(ko, ko_plan) == ClassicChoreoStatus::ok,
          "build kickoff ceremony for history");
    check(classic_choreo_history_trigger_plan(state, ring, ko_plan) == ClassicChoreoStatus::ok,
          "history trigger kickoff plan");
    expected_digests[0] = classic_choreography_state_digest(state);

    for (std::uint32_t t = 1u; t <= 45u; ++t) {
        check(classic_choreo_history_advance(state, ring, 1u) == ClassicChoreoStatus::ok,
              "history advance phase 1");
        if (t == 45u) {
            ClassicChoreoPkInput pk{};
            pk.outcome = ClassicChoreoPkOutcome::goal_scored;
            pk.shot_archetype = ClassicChoreoShotArchetype::tiger;
            ClassicChoreoDirectorPlan pk_plan{};
            check(classic_choreo_build_pk_plan(pk, pk_plan) == ClassicChoreoStatus::ok,
                  "build PK goal plan for history");
            check(classic_choreo_history_trigger_plan(state, ring, pk_plan) == ClassicChoreoStatus::ok,
                  "history trigger PK plan");
        }
        expected_digests[t] = classic_choreography_state_digest(state);
    }

    for (std::uint32_t t = 46u; t <= 115u; ++t) {
        check(classic_choreo_history_advance(state, ring, 1u) == ClassicChoreoStatus::ok,
              "history advance phase 2");
        if (t == 60u) {
            check(classic_choreo_history_set_speed_mode(state, ring, ClassicChoreoSpeedMode::fast_2x) ==
                      ClassicChoreoStatus::ok,
                  "history speed change");
        }
        expected_digests[t] = classic_choreography_state_digest(state);
    }

    // Scrub backward and forward across every single recorded tick!
    ClassicChoreographyState scrubbed{};
    for (int t = 115; t >= 0; --t) {
        check(classic_choreo_seek_frame(scrubbed, ring, static_cast<std::uint32_t>(t)) ==
                  ClassicChoreoStatus::ok,
              "backward seek succeeds");
        check(classic_choreography_state_digest(scrubbed) == expected_digests[static_cast<std::size_t>(t)],
              "backward seek produces bit-identical state digest");
    }
    for (std::uint32_t t = 0u; t <= 115u; t += 7u) {
        check(classic_choreo_seek_frame(scrubbed, ring, t) == ClassicChoreoStatus::ok,
              "forward seek succeeds");
        check(classic_choreography_state_digest(scrubbed) == expected_digests[t],
              "forward seek produces bit-identical state digest");
    }

    // Atomic out-of-bounds seek rejection.
    {
        const ClassicChoreographyState snap = scrubbed;
        check(classic_choreo_seek_frame(scrubbed, ring, 999u) == ClassicChoreoStatus::out_of_bounds,
              "reject seek past latest_tick");
        check(std::memcmp(&snap, &scrubbed, sizeof(ClassicChoreographyState)) == 0,
              "failed seek leaves state byte-for-byte unchanged");
    }

    // Ring wrap stress (> kClassicChoreoHistoryCapacity = 16 events).
    ClassicChoreoCommand step_cmd = make_valid_cmd(
        ClassicChoreoBeatKind::dribble_stride,
        ClassicChoreoMatchPhaseCategory::field_dribble);
    for (std::uint32_t w = 0u; w < 24u; ++w) {
        check(classic_choreo_history_trigger(state, ring, step_cmd) == ClassicChoreoStatus::ok,
              "ring wrap trigger");
        check(classic_choreo_history_advance(state, ring, 3u) == ClassicChoreoStatus::ok,
              "ring wrap advance");
    }
    const std::uint64_t wrapped_live_digest = classic_choreography_state_digest(state);
    ClassicChoreographyState wrapped_seek{};
    check(classic_choreo_seek_frame(wrapped_seek, ring, ring.latest_tick) == ClassicChoreoStatus::ok &&
              classic_choreography_state_digest(wrapped_seek) == wrapped_live_digest,
          "ring wrap seek to latest_tick matches live digest bit-identically");

    check(zero_allocs.count() == 0u,
          "PK, ceremony, net/post curves, history ring, and seek perform 0 heap allocations");
}

} // namespace

int main() {
    try {
        test_key_mappings_and_beat_table();
        test_dribble_stride_and_duel_clash();
        test_special_shot_chain_and_keeper_outcomes_and_net_ripple();
        test_kickoff_halftime_ft_pk_banners_and_speeds();
        test_atomic_validation_and_bounds();
        test_deterministic_digests_and_zero_alloc_steady_state();
        test_shot_archetypes_and_keeper_reaction_director();
        test_pk_ceremony_curves_and_replay_seek();

        std::cout << "[PASS] classic_cinematic_choreography_tests checks=" << g_checks
                  << " allocs=" << g_tracked_heap_allocs.load(std::memory_order_relaxed)
                  << "\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "[FAIL] " << e.what() << "\n";
        return 1;
    }
}
