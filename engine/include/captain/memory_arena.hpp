#pragma once

#include "captain/match_runtime.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <string_view>
#include <type_traits>
#include <utility>

namespace captain {

inline constexpr std::size_t kCacheLineBytes = 64u;
inline constexpr std::size_t kMatchStageSliceCount = 34u;
inline constexpr std::size_t kDefaultFrameScratchBytes = 1024u * 1024u;
inline constexpr std::size_t kDefaultMatchPersistentBytes = 2u * 1024u * 1024u;

constexpr bool is_power_of_two(std::size_t value) noexcept {
    return value != 0u && (value & (value - 1u)) == 0u;
}

constexpr std::size_t align_up(std::size_t value, std::size_t alignment) noexcept {
    if (!is_power_of_two(alignment)) {
        return value;
    }
    const std::size_t mask = alignment - 1u;
    if (value > static_cast<std::size_t>(-1) - mask) {
        return static_cast<std::size_t>(-1);
    }
    return (value + mask) & ~mask;
}

struct ArenaTelemetry {
    std::size_t capacity_bytes = 0u;
    std::size_t used_bytes = 0u;
    std::size_t peak_bytes = 0u;
    std::size_t allocation_count = 0u;
    std::size_t peak_allocation_count = 0u;
    std::size_t reset_count = 0u;
    std::size_t failed_allocations = 0u;
};

class LinearArena {
public:
    LinearArena() noexcept = default;
    explicit LinearArena(std::size_t capacity_bytes);
    LinearArena(void* external_buffer, std::size_t capacity_bytes) noexcept;

    ~LinearArena() noexcept;

    LinearArena(const LinearArena&) = delete;
    LinearArena& operator=(const LinearArena&) = delete;
    LinearArena(LinearArena&& other) noexcept;
    LinearArena& operator=(LinearArena&& other) noexcept;

    void* allocate(std::size_t size_bytes, std::size_t alignment = kCacheLineBytes) noexcept;
    void* allocate_zeroed(std::size_t size_bytes, std::size_t alignment = kCacheLineBytes) noexcept;

    template <typename T>
    T* allocate_array(std::size_t count, std::size_t alignment = alignof(T)) noexcept {
        if (count == 0u) {
            return nullptr;
        }
        if (count > static_cast<std::size_t>(-1) / sizeof(T)) {
            ++failed_allocations_;
            return nullptr;
        }
        const std::size_t effective_align = (std::max)(alignment, alignof(T));
        return static_cast<T*>(allocate_zeroed(count * sizeof(T), effective_align));
    }

    template <typename T, typename... Args>
    T* emplace(Args&&... args) {
        static_assert(std::is_trivially_destructible<T>::value,
            "LinearArena::emplace requires trivially destructible types");
        void* mem = allocate(sizeof(T), (std::max)(alignof(T), kCacheLineBytes));
        if (mem == nullptr) {
            return nullptr;
        }
        return ::new (mem) T(std::forward<Args>(args)...);
    }

    std::string_view allocate_string(std::string_view text) noexcept;

    std::size_t save_marker() const noexcept { return used_bytes_; }
    void restore_marker(std::size_t marker) noexcept;

    void reset() noexcept;
    void reset_peak_telemetry() noexcept;

    ArenaTelemetry telemetry() const noexcept;
    std::size_t capacity() const noexcept { return capacity_bytes_; }
    std::size_t used() const noexcept { return used_bytes_; }
    std::size_t remaining() const noexcept { return capacity_bytes_ - used_bytes_; }
    const std::byte* base_ptr() const noexcept { return base_; }
    bool is_cache_line_aligned() const noexcept;
    bool owns_storage() const noexcept { return owns_storage_; }

private:
    void release_storage() noexcept;

    std::byte* raw_storage_ = nullptr;
    std::byte* base_ = nullptr;
    std::size_t capacity_bytes_ = 0u;
    std::size_t used_bytes_ = 0u;
    std::size_t peak_bytes_ = 0u;
    std::size_t allocation_count_ = 0u;
    std::size_t peak_allocation_count_ = 0u;
    std::size_t reset_count_ = 0u;
    std::size_t failed_allocations_ = 0u;
    bool owns_storage_ = false;
};

struct FrameScratchTelemetry {
    ArenaTelemetry arena{};
    std::uint64_t frame_index = 0u;
    std::size_t last_frame_bytes = 0u;
    std::size_t peak_frame_bytes = 0u;
    std::size_t frame_overflow_count = 0u;
};

class FrameScratchArena {
public:
    explicit FrameScratchArena(std::size_t capacity_bytes = kDefaultFrameScratchBytes);
    FrameScratchArena(void* external_buffer, std::size_t capacity_bytes) noexcept;

    void begin_frame() noexcept;
    void end_frame() noexcept;
    void reset() noexcept;
    void reset_peak_telemetry() noexcept;

    void* allocate(std::size_t size_bytes, std::size_t alignment = kCacheLineBytes) noexcept;
    void* allocate_zeroed(std::size_t size_bytes, std::size_t alignment = kCacheLineBytes) noexcept;

    template <typename T>
    T* allocate_array(std::size_t count, std::size_t alignment = alignof(T)) noexcept {
        return arena_.allocate_array<T>(count, alignment);
    }

    template <typename T, typename... Args>
    T* emplace(Args&&... args) {
        return arena_.emplace<T>(std::forward<Args>(args)...);
    }

    std::string_view allocate_string(std::string_view text) noexcept {
        return arena_.allocate_string(text);
    }

    std::size_t save_marker() const noexcept { return arena_.save_marker(); }
    void restore_marker(std::size_t marker) noexcept { arena_.restore_marker(marker); }

    FrameScratchTelemetry telemetry() const noexcept;
    const LinearArena& raw_arena() const noexcept { return arena_; }
    LinearArena& raw_arena() noexcept { return arena_; }

private:
    LinearArena arena_;
    std::uint64_t frame_index_ = 0u;
    std::size_t last_frame_bytes_ = 0u;
    std::size_t peak_frame_bytes_ = 0u;
    std::size_t frame_overflow_count_ = 0u;
    std::size_t failed_at_frame_start_ = 0u;
};

class ScopedFrameScratchMarker {
public:
    explicit ScopedFrameScratchMarker(FrameScratchArena& arena) noexcept
        : arena_(arena), marker_(arena.save_marker()) {}
    ~ScopedFrameScratchMarker() noexcept { arena_.restore_marker(marker_); }

    ScopedFrameScratchMarker(const ScopedFrameScratchMarker&) = delete;
    ScopedFrameScratchMarker& operator=(const ScopedFrameScratchMarker&) = delete;

private:
    FrameScratchArena& arena_;
    std::size_t marker_ = 0u;
};

struct MatchStageSliceEntry {
    std::uint8_t stage = 0u;
    bool has_fixture_record = false;
    const std::uint8_t* fixture_record_data = nullptr;
    std::size_t fixture_record_size = 0u;
    std::uint8_t campaign_id = 0u;
    std::uint8_t loss_destination = 0u;
    std::uint8_t win_event = 0u;
    std::uint64_t slice_fingerprint_fnv1a = 0u;
};

struct MatchStageSliceCache {
    std::array<MatchStageSliceEntry, kMatchStageSliceCount> stages{};
    std::size_t populated_stage_count = 0u;
    std::array<std::uint8_t, 32> source_payload_sha256{};
    bool has_progression = false;
    bool has_result_routes = false;
};

struct MatchStageCacheTelemetry {
    std::size_t populated_stage_count = 0u;
    std::uint64_t cache_hits = 0u;
    std::uint64_t cache_misses = 0u;
    std::uint64_t stage_switches = 0u;
    bool has_active_stage = false;
    std::uint8_t active_stage_id = 0u;
};

class MatchPersistentArena {
public:
    explicit MatchPersistentArena(std::size_t capacity_bytes = kDefaultMatchPersistentBytes);

    void reset_match() noexcept;
    void reset_peak_telemetry() noexcept;
    void reset_stage_cache_telemetry() noexcept;

    void* allocate(std::size_t size_bytes, std::size_t alignment = kCacheLineBytes) noexcept {
        return arena_.allocate(size_bytes, alignment);
    }

    template <typename T>
    T* allocate_array(std::size_t count) noexcept {
        return arena_.allocate_array<T>(count);
    }

    // Atomically builds a deterministic 34-stage slice index inside the persistent arena
    // from read-only MatchContent. Leaves existing cache intact on failure.
    const MatchStageSliceCache* build_stage_slice_cache(const MatchContent& content) noexcept;

    const MatchStageSliceCache* stage_cache() const noexcept { return cached_slices_; }
    const MatchStageSliceEntry* find_stage_slice(std::uint8_t stage) const noexcept;

    // Populates a stage-selected MatchContent copy without mutating template_content.
    bool populate_stage_match_content(
        std::uint8_t stage,
        const MatchContent& template_content,
        MatchContent& out_content) const;

    ArenaTelemetry telemetry() const noexcept { return arena_.telemetry(); }
    MatchStageCacheTelemetry stage_cache_telemetry() const noexcept;
    const LinearArena& raw_arena() const noexcept { return arena_; }

private:
    LinearArena arena_;
    MatchStageSliceCache* cached_slices_ = nullptr;
    mutable std::uint64_t cache_hits_ = 0u;
    mutable std::uint64_t cache_misses_ = 0u;
    mutable std::uint64_t stage_switches_ = 0u;
    mutable bool has_active_stage_ = false;
    mutable std::uint8_t active_stage_id_ = 0u;
};

inline constexpr std::uint64_t kFrameBudget60HzUs = 16667u;
inline constexpr std::size_t kDefaultReplayFxCapacity = 128u;

struct ArenaBudgetSnapshot {
    std::size_t scratch_peak_bytes = 0u;
    std::size_t scratch_capacity_bytes = 0u;
    std::size_t match_arena_used_bytes = 0u;
    std::size_t match_arena_capacity_bytes = 0u;
    std::size_t match_arena_peak_bytes = 0u;
    std::uint64_t overflow_count = 0u;
    std::uint64_t frame_budget_overrun_count = 0u;
    std::uint32_t peak_lights = 0u;
    std::uint32_t peak_particles = 0u;
    std::uint32_t peak_shockwaves = 0u;
    std::uint32_t peak_auras = 0u;
    std::uint32_t replay_fx_capacity = static_cast<std::uint32_t>(kDefaultReplayFxCapacity);
    float scratch_high_water_pct = 0.0f;
    std::uint64_t total_events_dispatched = 0u;
    std::uint64_t pool_eviction_count = 0u;
    std::array<char, 17> fx_scene_digest{
        '0', '0', '0', '0', '0', '0', '0', '0',
        '0', '0', '0', '0', '0', '0', '0', '0', '\0'};
};

ArenaBudgetSnapshot make_arena_budget_snapshot(
    const FrameScratchArena& scratch,
    const MatchPersistentArena& persistent,
    std::uint64_t frame_budget_overrun_count = 0u) noexcept;

static_assert(std::is_trivially_copyable<ArenaTelemetry>::value,
    "ArenaTelemetry must remain trivially copyable");
static_assert(sizeof(ArenaTelemetry) <= 64u,
    "ArenaTelemetry footprint bound");
static_assert(std::is_trivially_copyable<FrameScratchTelemetry>::value,
    "FrameScratchTelemetry must remain trivially copyable");
static_assert(sizeof(FrameScratchTelemetry) <= 96u,
    "FrameScratchTelemetry footprint bound");
static_assert(std::is_trivially_copyable<ArenaBudgetSnapshot>::value,
    "ArenaBudgetSnapshot must remain trivially copyable");
static_assert(sizeof(ArenaBudgetSnapshot) <= 128u,
    "ArenaBudgetSnapshot footprint bound");
static_assert(std::is_trivially_copyable<MatchStageCacheTelemetry>::value &&
                  sizeof(MatchStageCacheTelemetry) <= 64u,
    "MatchStageCacheTelemetry must remain compact and trivially copyable");

} // namespace captain
