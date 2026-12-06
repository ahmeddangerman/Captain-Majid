#include "captain/memory_arena.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace captain;

std::size_t g_checks = 0u;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

void test_linear_arena_alignment_and_markers() {
    LinearArena arena(4096u);
    check(arena.is_cache_line_aligned(), "linear arena base must be 64-byte aligned");
    check(arena.capacity() >= 4096u, "capacity must be at least requested bytes");

    void* p1 = arena.allocate(13u);
    check(p1 != nullptr, "first allocation succeeds");
    check((reinterpret_cast<std::uintptr_t>(p1) % kCacheLineBytes) == 0u,
        "default allocation is cache-line aligned");

    void* p2 = arena.allocate(17u, 16u);
    check(p2 != nullptr, "16-byte aligned allocation succeeds");
    check((reinterpret_cast<std::uintptr_t>(p2) % 16u) == 0u, "16-byte alignment honored");

    const std::size_t marker = arena.save_marker();
    std::string_view s = arena.allocate_string("captain_majid_arena");
    check(s == "captain_majid_arena", "arena string copy matches");
    check(arena.used() > marker, "marker advances after string allocation");
    arena.restore_marker(marker);
    check(arena.used() == marker, "restore_marker rolls back used bytes");

    // Non-power-of-two alignment and overflow must fail cleanly without corrupting state.
    const std::size_t used_before = arena.used();
    check(arena.allocate(32u, 24u) == nullptr, "invalid non-pow2 alignment rejected");
    check(arena.allocate(1024u * 1024u) == nullptr, "oversized allocation rejected");
    check(arena.used() == used_before, "failed allocations do not advance offset");
    check(arena.telemetry().failed_allocations == 2u, "failed allocation count recorded");

    // External unaligned buffer still produces 64-byte aligned arena base.
    alignas(64) std::array<std::uint8_t, 512> raw{};
    LinearArena ext(raw.data() + 3u, raw.size() - 3u);
    check(!ext.owns_storage(), "external arena does not own storage");
    check(ext.is_cache_line_aligned(), "external arena aligns base forward to 64 bytes");
    void* p3 = ext.allocate(64u);
    check(p3 != nullptr && (reinterpret_cast<std::uintptr_t>(p3) % kCacheLineBytes) == 0u,
        "external allocation is 64-byte aligned");
}

void test_frame_scratch_arena_o1_reset_and_watermark() {
    FrameScratchArena scratch(2048u);
    scratch.begin_frame();
    auto* arr = scratch.allocate_array<std::uint32_t>(128u);
    check(arr != nullptr, "frame 1 array allocated");
    scratch.end_frame();

    const FrameScratchTelemetry t1 = scratch.telemetry();
    check(t1.frame_index == 1u, "frame index increments");
    check(t1.last_frame_bytes >= 512u, "last_frame_bytes tracks frame 1 usage");
    check(t1.peak_frame_bytes == t1.last_frame_bytes, "peak equals frame 1 usage");

    {
        ScopedFrameScratchMarker scope(scratch);
        void* tmp = scratch.allocate(256u);
        check(tmp != nullptr, "scoped allocation succeeds");
        (void)scope;
    }

    scratch.begin_frame();
    check(scratch.raw_arena().used() == 0u, "begin_frame resets used bytes in O(1)");
    void* small = scratch.allocate(64u);
    check(small != nullptr, "frame 2 allocation succeeds");
    scratch.end_frame();

    const FrameScratchTelemetry t2 = scratch.telemetry();
    check(t2.frame_index == 2u, "frame 2 index recorded");
    check(t2.last_frame_bytes == 64u, "frame 2 last_frame_bytes reflects smaller frame");
    check(t2.peak_frame_bytes >= 512u, "high-water mark persists across O(1) resets");
    check(t2.arena.reset_count == 2u, "reset count increments");
}

void test_match_persistent_arena_34_stage_slice_cache() {
    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    content->data->source_payload_sha256[0] = 0xABu;
    content->data->source_payload_sha256[31] = 0xCDu;

    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    auto prog = std::make_shared<ClassicProgressionContent>();
    auto routes = std::make_shared<ClassicOriginalResultRoutes>();
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        catalog->team_records[s] = std::vector<std::uint8_t>{
            static_cast<std::uint8_t>(s + 1u),
            static_cast<std::uint8_t>(s * 3u),
            static_cast<std::uint8_t>(0xA0u + s)
        };
        prog->campaign_by_stage[s] = static_cast<std::uint8_t>(s / 6u);
        routes->loss_destination[s] = static_cast<std::uint8_t>(s);
        routes->win_event[s] = static_cast<std::uint8_t>(s + 10u);
    }
    content->data->classic_fixtures = catalog;
    content->data->classic_progression = prog;
    content->data->classic_result_routes = routes;

    MatchPersistentArena persistent(256u * 1024u);
    const MatchStageSliceCache* cache = persistent.build_stage_slice_cache(*content);
    check(cache != nullptr, "34-stage slice cache builds successfully");
    if (cache == nullptr) {
        return;
    }
    check(cache->populated_stage_count == kMatchStageSliceCount, "all 34 stages populated");
    check(cache->has_progression && cache->has_result_routes, "progression and routes cached");
    check(cache->source_payload_sha256[0] == 0xABu && cache->source_payload_sha256[31] == 0xCDu,
        "source sha256 copied");

    const MatchStageSliceEntry* s17 = persistent.find_stage_slice(17u);
    check(s17 != nullptr && s17->has_fixture_record && s17->fixture_record_size == 3u,
        "stage 17 slice present");
    if (s17 == nullptr || s17->fixture_record_data == nullptr) {
        return;
    }
    check(s17->fixture_record_data[0] == 18u && s17->win_event == 27u,
        "stage 17 fixture record and win event preserved");

    auto stage_content = std::make_unique<MatchContent>();
    check(persistent.populate_stage_match_content(17u, *content, *stage_content),
        "populate_stage_match_content succeeds");
    check(stage_content->data.has_value() &&
          stage_content->data->selected_classic_stage == std::optional<std::uint8_t>(static_cast<std::uint8_t>(17u)),
        "selected_classic_stage set to 17");
    check(!content->data->selected_classic_stage.has_value(),
        "source template MatchContent remains unmodified");

    // Atomic rollback if arena is too small.
    MatchPersistentArena tiny(128u);
    check(tiny.build_stage_slice_cache(*content) == nullptr,
        "undersized arena rejects 34-stage cache atomically");
    check(tiny.stage_cache() == nullptr && tiny.telemetry().used_bytes == 0u,
        "failed slice build rolls back marker to 0 bytes");
}

void test_arena_budget_snapshot_and_overflow_accounting() {
    FrameScratchArena scratch(1024u);
    MatchPersistentArena persistent(4096u);

    scratch.begin_frame();
    void* ok = scratch.allocate(256u, 64u);
    check(ok != nullptr, "256-byte scratch allocation succeeds");
    scratch.end_frame();

    const ArenaBudgetSnapshot clean = make_arena_budget_snapshot(scratch, persistent, 0u);
    check(clean.scratch_peak_bytes >= 256u &&
          clean.scratch_capacity_bytes >= 1024u &&
          clean.match_arena_capacity_bytes >= 4096u &&
          clean.overflow_count == 0u &&
          clean.frame_budget_overrun_count == 0u,
        "ArenaBudgetSnapshot reports scratch peak, capacity, match persistent, and zero overruns");

    scratch.begin_frame();
    void* too_big = scratch.allocate(8192u, 64u);
    check(too_big == nullptr, "oversized scratch allocation fails cleanly");
    scratch.end_frame();

    const ArenaBudgetSnapshot overflowed = make_arena_budget_snapshot(scratch, persistent, 2u);
    check(overflowed.overflow_count == 1u && overflowed.frame_budget_overrun_count == 2u,
        "ArenaBudgetSnapshot tracks scratch overflow_count and frame_budget_overrun_count");

    ArenaBudgetSnapshot bounded = clean;
    bounded.peak_lights = 18u;
    bounded.peak_particles = 512u;
    bounded.peak_shockwaves = 16u;
    bounded.peak_auras = 4u;
    bounded.total_events_dispatched = 99u;
    check(bounded.scratch_peak_bytes <= bounded.scratch_capacity_bytes &&
          bounded.match_arena_used_bytes <= bounded.match_arena_capacity_bytes &&
          bounded.overflow_count == 0u &&
          bounded.peak_lights == 18u &&
          bounded.peak_particles == 512u &&
          bounded.peak_shockwaves == 16u &&
          bounded.peak_auras == 4u &&
          bounded.total_events_dispatched == 99u,
        "ArenaBudgetSnapshot POD peak fields and capacity invariants preserve exact values");
}

void test_50_cycle_arena_reset_budget_stability() {
    FrameScratchArena scratch(4096u);
    MatchPersistentArena persistent(8192u);
    ArenaBudgetSnapshot first_snap{};
    for (int cycle = 0; cycle < 50; ++cycle) {
        scratch.begin_frame();
        void* block = scratch.allocate(512u, 64u);
        check(block != nullptr, "50-cycle scratch allocation succeeds cleanly");
        scratch.end_frame();

        ArenaBudgetSnapshot cur = make_arena_budget_snapshot(scratch, persistent, 0u);
        cur.fx_scene_digest = std::array<char, 17>{
            'a','b','c','d','0','1','2','3','4','5','6','7','8','9','e','f','\0'};
        scratch.begin_frame();
        check(cur.overflow_count == 0u &&
              cur.scratch_peak_bytes <= cur.scratch_capacity_bytes &&
              cur.replay_fx_capacity == kDefaultReplayFxCapacity &&
              scratch.raw_arena().used() == 0u,
            "50-cycle arena reset preserves bounded scratch peak, replay_fx_capacity, and zero overflow");
        scratch.end_frame();
        if (cycle == 0) {
            first_snap = cur;
        } else if (cycle == 49) {
            check(cur.scratch_peak_bytes == first_snap.scratch_peak_bytes &&
                  cur.match_arena_used_bytes == first_snap.match_arena_used_bytes &&
                  cur.overflow_count == first_snap.overflow_count &&
                  cur.fx_scene_digest == first_snap.fx_scene_digest,
                "ArenaBudgetSnapshot matches identically between cycle #1 and cycle #50");
        }
    }
}

void test_pod_footprint_and_win32_stack_bounds() {
    check(sizeof(MatchRuntimeState) <= 8192u,
        "MatchRuntimeState remains bounded under 8 KiB for Win32 stack safety");
    check(sizeof(ArenaTelemetry) <= 64u && sizeof(FrameScratchTelemetry) <= 96u &&
              sizeof(ArenaBudgetSnapshot) <= 128u,
        "Arena POD telemetry structs stay compact");
    check(std::is_trivially_copyable<ArenaBudgetSnapshot>::value &&
              std::is_trivially_copyable<MatchStageSliceCache>::value,
        "ArenaBudgetSnapshot and MatchStageSliceCache remain trivially copyable");
}

void test_match_arena_peak_and_scratch_high_water_reset() {
    FrameScratchArena scratch(1024u);
    MatchPersistentArena persistent(4096u);

    scratch.begin_frame();
    void* scratch_block = scratch.allocate(256u, 64u);
    check(scratch_block != nullptr, "256-byte scratch allocation succeeds");
    scratch.end_frame();

    void* persistent_block = persistent.allocate(512u, 64u);
    check(persistent_block != nullptr, "512-byte match persistent allocation succeeds");

    const ArenaBudgetSnapshot peak_snap = make_arena_budget_snapshot(scratch, persistent, 1u);
    check(peak_snap.scratch_peak_bytes >= 256u &&
          peak_snap.scratch_high_water_pct >= 24.9f &&
          peak_snap.scratch_high_water_pct <= 100.0f &&
          peak_snap.match_arena_peak_bytes >= 512u &&
          peak_snap.match_arena_used_bytes == peak_snap.match_arena_peak_bytes,
        "ArenaBudgetSnapshot tracks scratch_high_water_pct and match_arena_peak_bytes");

    scratch.begin_frame();
    check(scratch.allocate(8192u, 64u) == nullptr, "oversized scratch allocation fails cleanly");
    scratch.end_frame();
    const ArenaBudgetSnapshot pre_reset = make_arena_budget_snapshot(scratch, persistent, 0u);
    check(pre_reset.overflow_count == 1u, "overflow recorded prior to peak reset");

    scratch.reset_peak_telemetry();
    persistent.reset_peak_telemetry();
    const ArenaBudgetSnapshot post_reset = make_arena_budget_snapshot(scratch, persistent, 0u);
    check(post_reset.scratch_peak_bytes == 0u &&
          post_reset.scratch_high_water_pct == 0.0f &&
          post_reset.overflow_count == 0u &&
          post_reset.match_arena_peak_bytes == post_reset.match_arena_used_bytes &&
          post_reset.match_arena_used_bytes >= 512u,
        "reset_peak_telemetry clears scratch peak/pct/overflows while preserving live persistent high-water floor");

    persistent.reset_match();
    persistent.reset_peak_telemetry();
    const ArenaBudgetSnapshot empty_reset = make_arena_budget_snapshot(scratch, persistent, 0u);
    check(empty_reset.match_arena_used_bytes == 0u &&
          empty_reset.match_arena_peak_bytes == 0u,
        "reset_match + reset_peak_telemetry zeroes persistent arena peak cleanly");
}

void test_stage_cache_telemetry_hits_misses_and_switches() {
    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        catalog->team_records[s] = std::vector<std::uint8_t>{static_cast<std::uint8_t>(s + 1u)};
    }
    content->data->classic_fixtures = catalog;

    MatchPersistentArena persistent(256u * 1024u);
    check(persistent.build_stage_slice_cache(*content) != nullptr,
        "stage cache builds cleanly for telemetry tracking");
    const MatchStageCacheTelemetry init_t = persistent.stage_cache_telemetry();
    check(init_t.populated_stage_count == kMatchStageSliceCount &&
          init_t.cache_hits == 0u &&
          init_t.cache_misses == 0u &&
          init_t.stage_switches == 0u &&
          !init_t.has_active_stage,
        "initial stage_cache_telemetry starts at zero hits/misses/switches");

    check(persistent.find_stage_slice(17u) != nullptr,
        "first stage 17 slice cache lookup succeeds");
    check(persistent.find_stage_slice(17u) != nullptr &&
          persistent.find_stage_slice(3u) != nullptr &&
          persistent.find_stage_slice(99u) == nullptr,
        "stage cache repeat hit, stage 3 switch, and out-of-range miss execute cleanly");
    const MatchStageCacheTelemetry mid_t = persistent.stage_cache_telemetry();
    check(mid_t.cache_hits == 3u &&
          mid_t.cache_misses == 1u &&
          mid_t.stage_switches == 2u &&
          mid_t.has_active_stage &&
          mid_t.active_stage_id == 3u,
        "stage_cache_telemetry counts exact hits, misses, and distinct stage switches");

    auto out = std::make_unique<MatchContent>();
    check(persistent.populate_stage_match_content(5u, *content, *out),
        "populate_stage_match_content records stage switch cleanly");
    const MatchStageCacheTelemetry pop_t = persistent.stage_cache_telemetry();
    check(pop_t.cache_hits == 4u &&
          pop_t.stage_switches == 3u &&
          pop_t.active_stage_id == 5u,
        "populate_stage_match_content updates active_stage_id and hit/switch counters");

    persistent.reset_match();
    check(persistent.stage_cache_telemetry().populated_stage_count == 0u &&
          !persistent.stage_cache_telemetry().has_active_stage &&
          persistent.stage_cache_telemetry().cache_hits == 4u,
        "reset_match clears active stage while preserving cumulative hit telemetry until reset_stage_cache_telemetry");

    persistent.reset_stage_cache_telemetry();
    const MatchStageCacheTelemetry clr_t = persistent.stage_cache_telemetry();
    check(clr_t.cache_hits == 0u && clr_t.cache_misses == 0u && clr_t.stage_switches == 0u,
        "reset_stage_cache_telemetry zeroes all stage cache counters cleanly");
}

} // namespace

int main() {
    test_linear_arena_alignment_and_markers();
    test_frame_scratch_arena_o1_reset_and_watermark();
    test_match_persistent_arena_34_stage_slice_cache();
    test_arena_budget_snapshot_and_overflow_accounting();
    test_50_cycle_arena_reset_budget_stability();
    test_pod_footprint_and_win32_stack_bounds();
    test_match_arena_peak_and_scratch_high_water_reset();
    test_stage_cache_telemetry_hits_misses_and_switches();
    return g_checks > 0u ? 0 : 1;
}
