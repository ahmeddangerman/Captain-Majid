#include "captain/memory_arena.hpp"
#include "captain/classic_fixture_content.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <stdexcept>

namespace captain {
namespace {

constexpr std::uint64_t kFnv1aOffsetBasis = 14695981039346656037ull;
constexpr std::uint64_t kFnv1aPrime = 1099511628211ull;

void fnv1a_mix_byte(std::uint64_t& hash, std::uint8_t byte) noexcept {
    hash ^= static_cast<std::uint64_t>(byte);
    hash *= kFnv1aPrime;
}

std::uint64_t compute_stage_slice_fingerprint(const MatchStageSliceEntry& entry) noexcept {
    std::uint64_t h = kFnv1aOffsetBasis;
    fnv1a_mix_byte(h, entry.stage);
    fnv1a_mix_byte(h, entry.has_fixture_record ? 1u : 0u);
    fnv1a_mix_byte(h, entry.campaign_id);
    fnv1a_mix_byte(h, entry.loss_destination);
    fnv1a_mix_byte(h, entry.win_event);
    for (std::size_t i = 0u; i < 8u; ++i) {
        fnv1a_mix_byte(h, static_cast<std::uint8_t>((entry.fixture_record_size >> (i * 8u)) & 0xFFu));
    }
    if (entry.fixture_record_data != nullptr) {
        for (std::size_t i = 0u; i < entry.fixture_record_size; ++i) {
            fnv1a_mix_byte(h, entry.fixture_record_data[i]);
        }
    }
    return h;
}

} // namespace

LinearArena::LinearArena(std::size_t capacity_bytes) {
    if (capacity_bytes == 0u) {
        return;
    }
    const std::size_t aligned_capacity = align_up(capacity_bytes, kCacheLineBytes);
    raw_storage_ = static_cast<std::byte*>(
        ::operator new(aligned_capacity, std::align_val_t{kCacheLineBytes}));
    std::memset(raw_storage_, 0, aligned_capacity);
    base_ = raw_storage_;
    capacity_bytes_ = aligned_capacity;
    owns_storage_ = true;
}

LinearArena::LinearArena(void* external_buffer, std::size_t capacity_bytes) noexcept {
    if (external_buffer == nullptr || capacity_bytes == 0u) {
        return;
    }
    const std::uintptr_t raw_addr = reinterpret_cast<std::uintptr_t>(external_buffer);
    const std::uintptr_t aligned_addr =
        (raw_addr + (kCacheLineBytes - 1u)) & ~static_cast<std::uintptr_t>(kCacheLineBytes - 1u);
    const std::size_t padding = static_cast<std::size_t>(aligned_addr - raw_addr);
    if (padding >= capacity_bytes) {
        return;
    }
    raw_storage_ = static_cast<std::byte*>(external_buffer);
    base_ = reinterpret_cast<std::byte*>(aligned_addr);
    capacity_bytes_ = capacity_bytes - padding;
    owns_storage_ = false;
}

LinearArena::~LinearArena() noexcept {
    release_storage();
}

LinearArena::LinearArena(LinearArena&& other) noexcept
    : raw_storage_(other.raw_storage_),
      base_(other.base_),
      capacity_bytes_(other.capacity_bytes_),
      used_bytes_(other.used_bytes_),
      peak_bytes_(other.peak_bytes_),
      allocation_count_(other.allocation_count_),
      peak_allocation_count_(other.peak_allocation_count_),
      reset_count_(other.reset_count_),
      failed_allocations_(other.failed_allocations_),
      owns_storage_(other.owns_storage_) {
    other.raw_storage_ = nullptr;
    other.base_ = nullptr;
    other.capacity_bytes_ = 0u;
    other.used_bytes_ = 0u;
    other.peak_bytes_ = 0u;
    other.allocation_count_ = 0u;
    other.peak_allocation_count_ = 0u;
    other.reset_count_ = 0u;
    other.failed_allocations_ = 0u;
    other.owns_storage_ = false;
}

LinearArena& LinearArena::operator=(LinearArena&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    release_storage();
    raw_storage_ = other.raw_storage_;
    base_ = other.base_;
    capacity_bytes_ = other.capacity_bytes_;
    used_bytes_ = other.used_bytes_;
    peak_bytes_ = other.peak_bytes_;
    allocation_count_ = other.allocation_count_;
    peak_allocation_count_ = other.peak_allocation_count_;
    reset_count_ = other.reset_count_;
    failed_allocations_ = other.failed_allocations_;
    owns_storage_ = other.owns_storage_;

    other.raw_storage_ = nullptr;
    other.base_ = nullptr;
    other.capacity_bytes_ = 0u;
    other.used_bytes_ = 0u;
    other.peak_bytes_ = 0u;
    other.allocation_count_ = 0u;
    other.peak_allocation_count_ = 0u;
    other.reset_count_ = 0u;
    other.failed_allocations_ = 0u;
    other.owns_storage_ = false;
    return *this;
}

void LinearArena::release_storage() noexcept {
    if (owns_storage_ && raw_storage_ != nullptr) {
        ::operator delete(raw_storage_, std::align_val_t{kCacheLineBytes});
    }
    raw_storage_ = nullptr;
    base_ = nullptr;
    capacity_bytes_ = 0u;
    used_bytes_ = 0u;
    owns_storage_ = false;
}

void* LinearArena::allocate(std::size_t size_bytes, std::size_t alignment) noexcept {
    if (size_bytes == 0u) {
        return nullptr;
    }
    if (base_ == nullptr || !is_power_of_two(alignment)) {
        ++failed_allocations_;
        return nullptr;
    }
    const std::size_t effective_align = std::max<std::size_t>(alignment, 1u);
    const std::size_t aligned_offset = align_up(used_bytes_, effective_align);
    if (aligned_offset == static_cast<std::size_t>(-1) ||
        aligned_offset > capacity_bytes_ ||
        size_bytes > capacity_bytes_ - aligned_offset) {
        ++failed_allocations_;
        return nullptr;
    }
    void* ptr = base_ + aligned_offset;
    used_bytes_ = aligned_offset + size_bytes;
    ++allocation_count_;
    peak_bytes_ = std::max(peak_bytes_, used_bytes_);
    peak_allocation_count_ = std::max(peak_allocation_count_, allocation_count_);
    return ptr;
}

void* LinearArena::allocate_zeroed(std::size_t size_bytes, std::size_t alignment) noexcept {
    void* ptr = allocate(size_bytes, alignment);
    if (ptr != nullptr) {
        std::memset(ptr, 0, size_bytes);
    }
    return ptr;
}

std::string_view LinearArena::allocate_string(std::string_view text) noexcept {
    char* buffer = allocate_array<char>(text.size() + 1u, alignof(char));
    if (buffer == nullptr) {
        return {};
    }
    if (!text.empty()) {
        std::memcpy(buffer, text.data(), text.size());
    }
    buffer[text.size()] = '\0';
    return std::string_view(buffer, text.size());
}

void LinearArena::restore_marker(std::size_t marker) noexcept {
    if (marker <= used_bytes_) {
        used_bytes_ = marker;
    }
}

void LinearArena::reset() noexcept {
    used_bytes_ = 0u;
    allocation_count_ = 0u;
    ++reset_count_;
}

void LinearArena::reset_peak_telemetry() noexcept {
    peak_bytes_ = used_bytes_;
    peak_allocation_count_ = allocation_count_;
    failed_allocations_ = 0u;
}

ArenaTelemetry LinearArena::telemetry() const noexcept {
    ArenaTelemetry t;
    t.capacity_bytes = capacity_bytes_;
    t.used_bytes = used_bytes_;
    t.peak_bytes = peak_bytes_;
    t.allocation_count = allocation_count_;
    t.peak_allocation_count = peak_allocation_count_;
    t.reset_count = reset_count_;
    t.failed_allocations = failed_allocations_;
    return t;
}

bool LinearArena::is_cache_line_aligned() const noexcept {
    if (base_ == nullptr) {
        return false;
    }
    return (reinterpret_cast<std::uintptr_t>(base_) % kCacheLineBytes) == 0u;
}

FrameScratchArena::FrameScratchArena(std::size_t capacity_bytes)
    : arena_(capacity_bytes) {}

FrameScratchArena::FrameScratchArena(void* external_buffer, std::size_t capacity_bytes) noexcept
    : arena_(external_buffer, capacity_bytes) {}

void FrameScratchArena::begin_frame() noexcept {
    arena_.reset();
    ++frame_index_;
    failed_at_frame_start_ = arena_.telemetry().failed_allocations;
}

void FrameScratchArena::end_frame() noexcept {
    const ArenaTelemetry t = arena_.telemetry();
    last_frame_bytes_ = t.used_bytes;
    peak_frame_bytes_ = std::max(peak_frame_bytes_, t.used_bytes);
    if (t.failed_allocations > failed_at_frame_start_) {
        ++frame_overflow_count_;
    }
}

void FrameScratchArena::reset() noexcept {
    arena_.reset();
}

void FrameScratchArena::reset_peak_telemetry() noexcept {
    peak_frame_bytes_ = arena_.used();
    frame_overflow_count_ = 0u;
    failed_at_frame_start_ = 0u;
    arena_.reset_peak_telemetry();
}

void* FrameScratchArena::allocate(std::size_t size_bytes, std::size_t alignment) noexcept {
    return arena_.allocate(size_bytes, alignment);
}

void* FrameScratchArena::allocate_zeroed(std::size_t size_bytes, std::size_t alignment) noexcept {
    return arena_.allocate_zeroed(size_bytes, alignment);
}

FrameScratchTelemetry FrameScratchArena::telemetry() const noexcept {
    FrameScratchTelemetry out;
    out.arena = arena_.telemetry();
    out.frame_index = frame_index_;
    out.last_frame_bytes = last_frame_bytes_;
    out.peak_frame_bytes = peak_frame_bytes_;
    out.frame_overflow_count = frame_overflow_count_;
    return out;
}

MatchPersistentArena::MatchPersistentArena(std::size_t capacity_bytes)
    : arena_(capacity_bytes) {}

void MatchPersistentArena::reset_match() noexcept {
    arena_.reset();
    cached_slices_ = nullptr;
    has_active_stage_ = false;
    active_stage_id_ = 0u;
}

void MatchPersistentArena::reset_peak_telemetry() noexcept {
    arena_.reset_peak_telemetry();
}

void MatchPersistentArena::reset_stage_cache_telemetry() noexcept {
    cache_hits_ = 0u;
    cache_misses_ = 0u;
    stage_switches_ = 0u;
    has_active_stage_ = false;
    active_stage_id_ = 0u;
}

MatchStageCacheTelemetry MatchPersistentArena::stage_cache_telemetry() const noexcept {
    MatchStageCacheTelemetry out{};
    out.populated_stage_count =
        cached_slices_ != nullptr ? cached_slices_->populated_stage_count : 0u;
    out.cache_hits = cache_hits_;
    out.cache_misses = cache_misses_;
    out.stage_switches = stage_switches_;
    out.has_active_stage = has_active_stage_;
    out.active_stage_id = active_stage_id_;
    return out;
}

const MatchStageSliceCache* MatchPersistentArena::build_stage_slice_cache(
    const MatchContent& content) noexcept {
    if (!content.data.has_value()) {
        return nullptr;
    }
    const std::size_t rollback_marker = arena_.save_marker();
    MatchStageSliceCache* cache = arena_.emplace<MatchStageSliceCache>();
    if (cache == nullptr) {
        arena_.restore_marker(rollback_marker);
        return nullptr;
    }

    const ShotContent& shot = *content.data;
    cache->source_payload_sha256 = shot.source_payload_sha256;
    cache->has_progression = static_cast<bool>(shot.classic_progression);
    cache->has_result_routes = static_cast<bool>(shot.classic_result_routes);

    std::size_t populated = 0u;
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        MatchStageSliceEntry& entry = cache->stages[s];
        entry.stage = static_cast<std::uint8_t>(s);
        if (shot.classic_progression) {
            entry.campaign_id = shot.classic_progression->campaign_by_stage[s];
        }
        if (shot.classic_result_routes) {
            entry.loss_destination = shot.classic_result_routes->loss_destination[s];
            entry.win_event = shot.classic_result_routes->win_event[s];
        }
        if (shot.classic_fixtures && shot.classic_fixtures->team_records[s].has_value()) {
            const auto& record = *shot.classic_fixtures->team_records[s];
            entry.has_fixture_record = true;
            entry.fixture_record_size = record.size();
            if (!record.empty()) {
                std::uint8_t* dst = arena_.allocate_array<std::uint8_t>(record.size(), kCacheLineBytes);
                if (dst == nullptr) {
                    arena_.restore_marker(rollback_marker);
                    return nullptr;
                }
                std::memcpy(dst, record.data(), record.size());
                entry.fixture_record_data = dst;
            }
            ++populated;
        }
        entry.slice_fingerprint_fnv1a = compute_stage_slice_fingerprint(entry);
    }
    cache->populated_stage_count = populated;
    cached_slices_ = cache;
    return cached_slices_;
}

const MatchStageSliceEntry* MatchPersistentArena::find_stage_slice(std::uint8_t stage) const noexcept {
    if (cached_slices_ == nullptr || stage >= kMatchStageSliceCount) {
        ++cache_misses_;
        return nullptr;
    }
    ++cache_hits_;
    if (!has_active_stage_ || active_stage_id_ != stage) {
        ++stage_switches_;
        has_active_stage_ = true;
        active_stage_id_ = stage;
    }
    return &cached_slices_->stages[stage];
}

bool MatchPersistentArena::populate_stage_match_content(
    std::uint8_t stage,
    const MatchContent& template_content,
    MatchContent& out_content) const {
    if (stage >= kMatchStageSliceCount || !template_content.data.has_value()) {
        ++cache_misses_;
        return false;
    }
    const MatchStageSliceEntry* entry = find_stage_slice(stage);
    if (entry == nullptr) {
        return false;
    }
    if (has_classic_fixture_selection_providers(*template_content.data)) {
        if (!entry->has_fixture_record) {
            return false;
        }
        if (&out_content != &template_content) {
            out_content = template_content;
        }
        try {
            select_classic_fixture_content_into(*out_content.data, stage, *out_content.data);
            return true;
        } catch (const std::invalid_argument&) {
            return false;
        }
    }
    if (&out_content != &template_content) {
        out_content = template_content;
    }
    out_content.data->selected_classic_stage = stage;
    if (entry->has_fixture_record && !out_content.data->classic_fixtures) {
        auto catalog = std::make_shared<ClassicFixtureCatalog>();
        if (entry->fixture_record_data != nullptr && entry->fixture_record_size > 0u) {
            catalog->team_records[stage] = std::vector<std::uint8_t>(
                entry->fixture_record_data,
                entry->fixture_record_data + entry->fixture_record_size);
        } else {
            catalog->team_records[stage] = std::vector<std::uint8_t>{};
        }
        out_content.data->classic_fixtures = catalog;
    }
    return true;
}

ArenaBudgetSnapshot make_arena_budget_snapshot(
    const FrameScratchArena& scratch,
    const MatchPersistentArena& persistent,
    std::uint64_t frame_budget_overrun_count) noexcept {
    const FrameScratchTelemetry scratch_t = scratch.telemetry();
    const ArenaTelemetry persistent_t = persistent.telemetry();
    const std::size_t scratch_peak = std::max(scratch_t.peak_frame_bytes, scratch_t.arena.peak_bytes);
    const std::uint64_t scratch_overflows = static_cast<std::uint64_t>(
        std::max(scratch_t.frame_overflow_count, scratch_t.arena.failed_allocations));
    ArenaBudgetSnapshot out{};
    out.scratch_peak_bytes = scratch_peak;
    out.scratch_capacity_bytes = scratch_t.arena.capacity_bytes;
    out.match_arena_used_bytes = persistent_t.used_bytes;
    out.match_arena_capacity_bytes = persistent_t.capacity_bytes;
    out.match_arena_peak_bytes = persistent_t.peak_bytes;
    out.overflow_count = scratch_overflows + static_cast<std::uint64_t>(persistent_t.failed_allocations);
    out.frame_budget_overrun_count = frame_budget_overrun_count;
    out.replay_fx_capacity = static_cast<std::uint32_t>(kDefaultReplayFxCapacity);
    const float raw_pct = (scratch_t.arena.capacity_bytes > 0u)
        ? (100.0f * static_cast<float>(scratch_peak) /
           static_cast<float>(scratch_t.arena.capacity_bytes))
        : 0.0f;
    out.scratch_high_water_pct = (std::min)(100.0f, (std::max)(0.0f, raw_pct));
    return out;
}

} // namespace captain
