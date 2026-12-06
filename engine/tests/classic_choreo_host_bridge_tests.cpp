#include "captain/classic_choreo_host_bridge.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <memory>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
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

std::string hex64(std::uint64_t v) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::hex << std::setw(16) << std::setfill('0') << v;
    return oss.str();
}

std::string build_manifest_json() {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << "{\"schema_version\":1,\"clip_keys\":[";
    for (std::size_t i = 0u; i < kClassicChoreoSpriteClipCount; ++i) {
        if (i > 0u) oss << ',';
        oss << '"' << classic_choreo_sprite_clip_key(static_cast<ClassicChoreoSpriteClip>(i)) << '"';
    }
    oss << "],\"portrait_expressions\":[";
    for (std::size_t i = 0u; i < kClassicChoreoPortraitExpressionCount; ++i) {
        if (i > 0u) oss << ',';
        oss << '"' << classic_choreo_portrait_expression_key(
                          static_cast<ClassicChoreoPortraitExpression>(i))
            << '"';
    }
    oss << "],\"shot_archetypes\":[";
    for (std::size_t i = 0u; i < kClassicChoreoShotArchetypeCount; ++i) {
        if (i > 0u) oss << ',';
        const auto arch = static_cast<ClassicChoreoShotArchetype>(i);
        const auto& spec = classic_choreo_shot_archetype_spec(arch);
        oss << "{\"name\":\"" << classic_choreo_shot_archetype_name(arch)
            << "\",\"windup_frames\":" << spec.windup_frames
            << ",\"launch_frames\":" << spec.launch_frames
            << ",\"flight_frames\":" << spec.flight_frames
            << ",\"hitstop_ticks\":" << static_cast<unsigned>(spec.hitstop_ticks)
            << ",\"shake_impulse_px\":" << static_cast<unsigned>(spec.shake_impulse_px)
            << ",\"windup_clip\":\"" << classic_choreo_sprite_clip_key(spec.windup_clip)
            << "\",\"launch_clip\":\"" << classic_choreo_sprite_clip_key(spec.launch_clip)
            << "\",\"windup_expr\":\"" << classic_choreo_portrait_expression_key(spec.windup_expr)
            << "\",\"launch_expr\":\"" << classic_choreo_portrait_expression_key(spec.launch_expr)
            << "\"}";
    }
    oss << "],\"keeper_reactions\":[";
    for (std::size_t i = 0u; i < kClassicChoreoKeeperReactionCount; ++i) {
        if (i > 0u) oss << ',';
        oss << '"' << classic_choreo_keeper_reaction_name(static_cast<ClassicChoreoKeeperReaction>(i))
            << '"';
    }
    oss << "],\"pk_outcomes\":[";
    for (std::size_t i = 0u; i < kClassicChoreoPkOutcomeCount; ++i) {
        if (i > 0u) oss << ',';
        oss << '"' << classic_choreo_pk_outcome_name(static_cast<ClassicChoreoPkOutcome>(i)) << '"';
    }
    oss << "],\"ceremonies\":[";
    for (std::size_t i = 0u; i < kClassicChoreoCeremonyKindCount; ++i) {
        if (i > 0u) oss << ',';
        oss << '"' << classic_choreo_ceremony_kind_name(static_cast<ClassicChoreoCeremonyKind>(i)) << '"';
    }
    oss << "]}";
    return oss.str();
}

std::string export_single_timeline_json(
    const std::string& timeline_id,
    const std::string& category_kind,
    const ClassicChoreoDirectorPlan& plan,
    const ClassicChoreoHostSnapshot& snapshot) {
    auto bridge = std::make_unique<ClassicChoreoHostBridge>();
    if (bridge->sync_snapshot(snapshot) != ClassicChoreoStatus::ok) {
        throw std::runtime_error("Failed to sync snapshot for timeline " + timeline_id);
    }

    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(4);
    oss << "{\"schema_version\":1,\"timeline_id\":\"" << timeline_id
        << "\",\"category\":\"" << category_kind
        << "\",\"script\":" << export_choreography_script_json(plan)
        << ",\"frames\":[";

    float max_net_ripple = 0.0f;
    float max_post_disp = 0.0f;
    std::uint32_t total_frames = 0u;
    std::uint64_t mid_digest = 0u;
    std::uint32_t mid_tick = 0u;
    bool has_mid = false;

    for (std::uint32_t tick = 0u; tick <= 200u; ++tick) {
        const auto clips = bridge->resolve_presentation();
        const std::uint64_t dig = bridge->state_digest();
        if (tick == 12u) {
            mid_digest = dig;
            mid_tick = bridge->current_tick();
            has_mid = true;
        }
        if (clips.net_ripple_norm > max_net_ripple) {
            max_net_ripple = clips.net_ripple_norm;
        }
        const float px = std::fabs(clips.post_clang_disp_x);
        const float py = std::fabs(clips.post_clang_disp_y);
        if (px > max_post_disp) max_post_disp = px;
        if (py > max_post_disp) max_post_disp = py;

        if (tick > 0u) {
            oss << ',';
        }
        oss << "{\"tick\":" << bridge->current_tick()
            << ",\"active\":" << (clips.active ? "true" : "false")
            << ",\"beat\":\"" << classic_choreo_beat_name(clips.beat_kind)
            << "\",\"sub_phase\":\"" << classic_choreo_sub_phase_name(clips.sub_phase)
            << "\",\"primary_clip\":\"" << clips.primary_clip_key()
            << "\",\"secondary_clip\":\"" << clips.secondary_clip_key()
            << "\",\"primary_expr\":\"" << clips.primary_expr_key()
            << "\",\"secondary_expr\":\"" << clips.secondary_expr_key()
            << "\",\"camera_zoom\":" << clips.camera_zoom
            << ",\"net_ripple_norm\":" << clips.net_ripple_norm
            << ",\"post_clang_disp_x\":" << clips.post_clang_disp_x
            << ",\"post_clang_disp_y\":" << clips.post_clang_disp_y
            << ",\"state_digest\":\"" << hex64(dig) << "\"}";

        total_frames = tick + 1u;
        if (!clips.active && tick > 0u) {
            break;
        }
        if (bridge->step_frame(1u) != ClassicChoreoStatus::ok) {
            throw std::runtime_error("step_frame failed for timeline " + timeline_id);
        }
    }

    const std::uint32_t end_tick = bridge->current_tick();
    const std::uint64_t final_digest = bridge->state_digest();
    if (has_mid) {
        if (bridge->seek_replay_frame(mid_tick) != ClassicChoreoStatus::ok ||
            bridge->state_digest() != mid_digest) {
            throw std::runtime_error("mid-timeline seek mismatch for " + timeline_id);
        }
    }
    if (bridge->seek_replay_frame(end_tick) != ClassicChoreoStatus::ok) {
        throw std::runtime_error("end-timeline seek failed for " + timeline_id);
    }
    const std::uint64_t seek_roundtrip_digest = bridge->state_digest();

    oss << "],\"total_frames\":" << total_frames
        << ",\"max_net_ripple_norm\":" << max_net_ripple
        << ",\"max_post_clang_disp\":" << max_post_disp
        << ",\"replay_seek_verified\":" << (seek_roundtrip_digest == final_digest ? "true" : "false")
        << ",\"final_state_digest\":\"" << hex64(final_digest)
        << "\",\"seek_roundtrip_digest\":\"" << hex64(seek_roundtrip_digest)
        << "\"}";
    return oss.str();
}

void write_text_file_or_throw(const std::filesystem::path& p, const std::string& content) {
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        throw std::runtime_error("Failed to open output file: " + p.string());
    }
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!ofs) {
        throw std::runtime_error("Failed writing output file: " + p.string());
    }
}

int run_export_sequence_json(const std::filesystem::path& out_dir) {
    if (out_dir.empty()) {
        std::cerr << "Error: empty output directory.\n";
        return 2;
    }
    if (std::filesystem::exists(out_dir) && !std::filesystem::is_directory(out_dir)) {
        std::cerr << "Error: output path exists and is not a directory: " << out_dir << "\n";
        return 2;
    }
    std::filesystem::create_directories(out_dir);

    std::size_t exported_count = 0u;
    std::ostringstream index_oss;
    index_oss.imbue(std::locale::classic());
    index_oss << "{\"schema_version\":1,\"files\":[";

    auto add_file = [&](const std::string& filename, const std::string& json_body) {
        write_text_file_or_throw(out_dir / filename, json_body);
        if (exported_count > 0u) {
            index_oss << ',';
        }
        index_oss << '"' << filename << '"';
        ++exported_count;
    };

    // 1. All 10 CT2 shot archetypes.
    for (std::size_t i = 0u; i < kClassicChoreoShotArchetypeCount; ++i) {
        const auto arch = static_cast<ClassicChoreoShotArchetype>(i);
        const auto reaction = (arch == ClassicChoreoShotArchetype::tiger ||
                               arch == ClassicChoreoShotArchetype::fire)
            ? ClassicChoreoKeeperReaction::blow_away_net
            : ClassicChoreoKeeperReaction::catch_clean;
        ClassicChoreoHostSnapshot s = make_base_snapshot(FieldSessionPhase::special_callback);
        s.has_special_move = true;
        s.shot_archetype = arch;
        s.keeper_reaction = reaction;

        ClassicChoreoDirectorInput din{};
        din.shot_archetype = arch;
        din.keeper_reaction = reaction;
        din.phase_category = ClassicChoreoMatchPhaseCategory::shot_windup;
        din.origin_x_px = s.ball_x_px;
        din.origin_y_px = s.ball_y_px;
        din.velocity_x = s.ball_vx;
        din.velocity_y = s.ball_vy;
        ClassicChoreoDirectorPlan plan{};
        if (classic_choreo_build_director_plan(din, plan) != ClassicChoreoStatus::ok) {
            throw std::runtime_error("build_director_plan failed in export");
        }
        const std::string name = std::string("shot_") + classic_choreo_shot_archetype_name(arch) + ".json";
        add_file(name, export_single_timeline_json(name, "shot_archetype", plan, s));
    }

    // 2. All 5 keeper reactions.
    for (std::size_t i = 0u; i < kClassicChoreoKeeperReactionCount; ++i) {
        const auto react = static_cast<ClassicChoreoKeeperReaction>(i);
        ClassicChoreoHostSnapshot s = make_base_snapshot(FieldSessionPhase::special_callback);
        s.has_special_move = true;
        s.shot_archetype = ClassicChoreoShotArchetype::drive;
        s.keeper_reaction = react;

        ClassicChoreoDirectorInput din{};
        din.shot_archetype = ClassicChoreoShotArchetype::drive;
        din.keeper_reaction = react;
        din.phase_category = ClassicChoreoMatchPhaseCategory::shot_windup;
        din.origin_x_px = s.ball_x_px;
        din.origin_y_px = s.ball_y_px;
        din.velocity_x = s.ball_vx;
        din.velocity_y = s.ball_vy;
        ClassicChoreoDirectorPlan plan{};
        if (classic_choreo_build_director_plan(din, plan) != ClassicChoreoStatus::ok) {
            throw std::runtime_error("build_director_plan failed in keeper export");
        }
        const std::string name = std::string("keeper_") + classic_choreo_keeper_reaction_name(react) + ".json";
        add_file(name, export_single_timeline_json(name, "keeper_reaction", plan, s));
    }

    // 3. All 3 PK outcomes.
    for (std::size_t i = 0u; i < kClassicChoreoPkOutcomeCount; ++i) {
        const auto outcome = static_cast<ClassicChoreoPkOutcome>(i);
        ClassicChoreoHostSnapshot s = make_base_snapshot(FieldSessionPhase::penalty_shootout_pending);
        s.is_pk_active = true;
        s.pk_outcome = outcome;
        s.shot_archetype = ClassicChoreoShotArchetype::drive;

        ClassicChoreoPkInput pk_in{};
        pk_in.outcome = outcome;
        pk_in.shot_archetype = ClassicChoreoShotArchetype::drive;
        ClassicChoreoDirectorPlan plan{};
        if (classic_choreo_build_pk_plan(pk_in, plan) != ClassicChoreoStatus::ok) {
            throw std::runtime_error("build_pk_plan failed in export");
        }
        const std::string name = std::string("pk_") + classic_choreo_pk_outcome_name(outcome) + ".json";
        add_file(name, export_single_timeline_json(name, "pk_outcome", plan, s));
    }

    // 4. All 4 match ceremonies.
    for (std::size_t i = 0u; i < kClassicChoreoCeremonyKindCount; ++i) {
        const auto cer = static_cast<ClassicChoreoCeremonyKind>(i);
        ClassicChoreoHostSnapshot s = make_base_snapshot(FieldSessionPhase::kickoff_control_pending);
        s.is_ceremony_active = true;
        s.ceremony = cer;

        ClassicChoreoCeremonyInput cer_in{};
        cer_in.ceremony = cer;
        ClassicChoreoDirectorPlan plan{};
        if (classic_choreo_build_ceremony_plan(cer_in, plan) != ClassicChoreoStatus::ok) {
            throw std::runtime_error("build_ceremony_plan failed in export");
        }
        const std::string name = std::string("ceremony_") + classic_choreo_ceremony_kind_name(cer) + ".json";
        add_file(name, export_single_timeline_json(name, "ceremony", plan, s));
    }

    index_oss << "],\"exported_count\":" << exported_count
              << ",\"manifest\":" << build_manifest_json() << "}";
    write_text_file_or_throw(out_dir / "manifest.json", index_oss.str());
    std::cout << index_oss.str() << "\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--export-manifest") {
            std::cout << build_manifest_json() << "\n";
            return 0;
        }
        if (argc == 3 && std::string_view(argv[1]) == "--export-sequence-json") {
            return run_export_sequence_json(std::filesystem::path(argv[2]));
        }
        if (argc != 1) {
            std::cerr << "Usage: " << (argc > 0 ? argv[0] : "host-bridge-tests")
                      << " [--export-manifest | --export-sequence-json <out_dir>]\n";
            return 2;
        }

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
