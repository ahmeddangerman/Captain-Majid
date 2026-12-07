#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace captain {

inline constexpr std::int32_t kClassicAnimTimelineQ12Unity = 4096;
inline constexpr std::uint16_t kClassicAnimTimelineFps = 60u;
inline constexpr std::uint32_t kClassicAnimTimelineFormatVersion = 1u;

inline constexpr std::int32_t kClassicAnimMaxSheetDimension = 16384;
inline constexpr std::size_t kClassicAnimMaxSheets = 128u;
inline constexpr std::size_t kClassicAnimMaxClips = 512u;
inline constexpr std::size_t kClassicAnimMaxFramesPerClip = 256u;
inline constexpr std::size_t kClassicAnimMaxTimelines = 256u;
inline constexpr std::size_t kClassicAnimMaxBeatsPerTimeline = 64u;
inline constexpr std::uint32_t kClassicAnimMaxFrameDurationTicks = 60000u;
inline constexpr std::uint64_t kClassicAnimMaxClipTotalTicks = 1000000ULL;
inline constexpr std::uint32_t kClassicAnimMaxTimelineDurationTicks = 600000u;
inline constexpr std::uint16_t kClassicAnimMaxHitstopTicks = 600u;
inline constexpr std::int32_t kClassicAnimMinScaleQ12 = 256;
inline constexpr std::int32_t kClassicAnimMaxScaleQ12 = 32768;
inline constexpr std::int32_t kClassicAnimMaxOffsetQ12 = 16777216;
inline constexpr std::int32_t kClassicAnimMaxShakeQ12 = 65536;
inline constexpr std::int32_t kClassicAnimMaxSpinSpeedQ12 = 65536;
inline constexpr std::size_t kClassicAnimMaxModJsonBytes = 2097152u;
inline constexpr std::size_t kClassicAnimMaxIdBytes = 64u;
inline constexpr std::size_t kClassicAnimMaxPathBytes = 256u;

enum class ClassicAnimInterpMode : std::uint8_t {
    step = 0u,
    linear = 1u
};

enum class ClassicAnimPlaybackMode : std::uint8_t {
    once = 0u,
    loop = 1u,
    ping_pong = 2u
};

enum class ClassicCutInBeatMarkerKind : std::uint8_t {
    none = 0u,
    duel_clash = 1u,
    charge_peak = 2u,
    release_impact = 3u,
    keeper_dive_stretch = 4u
};

enum class ClassicCutInLaneMode : std::uint8_t {
    single = 0u,
    split_screen_duel = 1u,
    special_shot_sequence = 2u
};

struct ClassicAnimAtlasSheetDef {
    std::string sheet_id{};
    std::int32_t sheet_width = 0;
    std::int32_t sheet_height = 0;
    std::string image_path{};
};

struct ClassicAnimClipFrameDef {
    std::string sheet_id{};
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t w = 0;
    std::int32_t h = 0;
    std::uint32_t duration_ticks = 1u;
    std::int32_t anchor_x = 0;
    std::int32_t anchor_y = 0;
    std::int32_t offset_x_q12 = 0;
    std::int32_t offset_y_q12 = 0;
    std::int32_t scale_x_q12 = kClassicAnimTimelineQ12Unity;
    std::int32_t scale_y_q12 = kClassicAnimTimelineQ12Unity;
    std::int32_t opacity_q12 = kClassicAnimTimelineQ12Unity;
    bool flip_x = false;
    ClassicAnimInterpMode interpolation = ClassicAnimInterpMode::linear;
};

struct ClassicAnimClipDef {
    std::string clip_id{};
    ClassicAnimPlaybackMode playback_mode = ClassicAnimPlaybackMode::loop;
    std::uint16_t ball_spin_ticks_per_phase = 4u;
    std::uint8_t ball_spin_phase_count = 4u;
    std::vector<ClassicAnimClipFrameDef> frames{};
};

struct ClassicCutInBeatMarkerDef {
    ClassicCutInBeatMarkerKind kind = ClassicCutInBeatMarkerKind::duel_clash;
    std::uint32_t trigger_tick = 0u;
    std::uint16_t hitstop_ticks = 0u;
    std::int32_t shake_amplitude_q12 = 0;
    std::int32_t flash_alpha_q12 = 0;
    std::int32_t split_ratio_q12 = 2048;
};

struct ClassicCutInTimelineDef {
    std::string timeline_id{};
    ClassicCutInLaneMode lane_mode = ClassicCutInLaneMode::split_screen_duel;
    std::uint32_t total_duration_ticks = 1u;
    bool loop = false;
    std::string primary_clip_id{};
    std::string secondary_clip_id{};
    bool primary_flip_x = false;
    bool secondary_flip_x = false;
    std::int32_t split_divider_q12 = 2048;
    std::int32_t speed_lines_intensity_q12 = 0;
    std::vector<ClassicCutInBeatMarkerDef> beat_markers{};
};

struct ClassicAnimTimelineModPack {
    std::uint32_t format_version = kClassicAnimTimelineFormatVersion;
    std::string pack_id{};
    std::uint16_t target_fps = kClassicAnimTimelineFps;
    std::vector<ClassicAnimAtlasSheetDef> sheets{};
    std::vector<ClassicAnimClipDef> clips{};
    std::vector<ClassicCutInTimelineDef> timelines{};
};

struct ClassicAnimSpritePose {
    bool valid = false;
    bool flip_x = false;
    std::uint16_t sheet_index = 0u;
    std::uint16_t clip_index = 0u;
    std::uint16_t frame_index = 0u;
    std::uint16_t next_frame_index = 0u;
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t w = 0;
    std::int32_t h = 0;
    std::int32_t anchor_x = 0;
    std::int32_t anchor_y = 0;
    std::int32_t offset_x_q12 = 0;
    std::int32_t offset_y_q12 = 0;
    std::int32_t scale_x_q12 = kClassicAnimTimelineQ12Unity;
    std::int32_t scale_y_q12 = kClassicAnimTimelineQ12Unity;
    std::int32_t opacity_q12 = kClassicAnimTimelineQ12Unity;
    std::int32_t frame_progress_q12 = 0;
    std::int32_t clip_progress_q12 = 0;
    std::uint64_t sheet_id_hash = 0u;
    std::uint64_t clip_id_hash = 0u;
};

static_assert(std::is_trivially_copyable_v<ClassicAnimSpritePose>,
              "ClassicAnimSpritePose must remain trivially copyable POD");
static_assert(sizeof(ClassicAnimSpritePose) <= 96u,
              "ClassicAnimSpritePose must remain compact <= 96 bytes");

struct ClassicSpriteAnimTimelinePoseSample {
    bool active = false;
    bool timeline_mode = false;
    bool completed = false;
    bool hitstop_active = false;
    ClassicCutInLaneMode lane_mode = ClassicCutInLaneMode::single;
    ClassicCutInBeatMarkerKind active_beat = ClassicCutInBeatMarkerKind::none;
    ClassicCutInBeatMarkerKind last_triggered_beat = ClassicCutInBeatMarkerKind::none;
    std::uint8_t triggered_beat_mask = 0u;
    std::uint8_t ball_spin_phase = 0u;
    std::uint8_t ball_spin_phase_count = 4u;
    std::uint16_t hitstop_remaining_ticks = 0u;
    std::uint16_t timeline_index = 0u;
    std::uint32_t timeline_tick = 0u;
    std::uint32_t timeline_duration_ticks = 0u;
    std::uint32_t active_beat_age_ticks = 0u;
    std::uint32_t beat_trigger_count = 0u;
    std::int32_t ball_spin_subphase_q12 = 0;
    std::int32_t split_divider_q12 = 2048;
    std::int32_t speed_lines_intensity_q12 = 0;
    std::int32_t shake_amplitude_q12 = 0;
    std::int32_t flash_alpha_q12 = 0;
    std::int32_t timeline_progress_q12 = 0;
    ClassicAnimSpritePose primary{};
    ClassicAnimSpritePose secondary{};
    std::uint64_t digest = 0u;
};

static_assert(std::is_trivially_copyable_v<ClassicSpriteAnimTimelinePoseSample>,
              "ClassicSpriteAnimTimelinePoseSample must remain trivially copyable POD");
static_assert(sizeof(ClassicSpriteAnimTimelinePoseSample) <= 256u,
              "ClassicSpriteAnimTimelinePoseSample must remain compact <= 256 bytes");

std::string_view to_string(ClassicAnimInterpMode mode) noexcept;
std::string_view to_string(ClassicAnimPlaybackMode mode) noexcept;
std::string_view to_string(ClassicCutInBeatMarkerKind kind) noexcept;
std::string_view to_string(ClassicCutInLaneMode mode) noexcept;

bool parse_classic_anim_interp_mode(std::string_view name, ClassicAnimInterpMode& out_mode) noexcept;
bool parse_classic_anim_playback_mode(std::string_view name, ClassicAnimPlaybackMode& out_mode) noexcept;
bool parse_classic_cutin_beat_marker_kind(std::string_view name, ClassicCutInBeatMarkerKind& out_kind) noexcept;
bool parse_classic_cutin_lane_mode(std::string_view name, ClassicCutInLaneMode& out_mode) noexcept;

constexpr std::uint8_t classic_cutin_beat_bit(ClassicCutInBeatMarkerKind kind) noexcept {
    const auto idx = static_cast<std::uint8_t>(kind);
    return (idx >= 1u && idx <= 4u) ? static_cast<std::uint8_t>(1u << idx) : 0u;
}

// Deterministic 64-bit integer Q12 linear interpolation (t_q12 clamped to [0, 4096]).
std::int32_t classic_anim_lerp_q12(std::int32_t a, std::int32_t b, std::int32_t t_q12) noexcept;

// Overflow-safe validation of sheets, atlas frame bounds, non-zero durations, and timelines.
bool validate_classic_anim_timeline_mod_pack(
    const ClassicAnimTimelineModPack& pack,
    std::string* error_out = nullptr);

// Strict JSON parser & serializer (atomic on error: out_pack remains byte-for-byte unchanged).
bool parse_classic_anim_timeline_mod_json(
    std::string_view json_utf8,
    ClassicAnimTimelineModPack& out_pack,
    std::string* error_out = nullptr);
std::string serialize_classic_anim_timeline_mod_json(const ClassicAnimTimelineModPack& pack);

// Minimal synthetic foundation pack for engine self-checks and tests (zero creative assets).
ClassicAnimTimelineModPack build_minimal_synthetic_anim_timeline_pack();

// Zero-allocation runtime animation clip & cut-in choreography evaluator.
// Heap memory is touched ONLY in load_mod_pack() / load_minimal_synthetic_pack() / clear().
// advance(), sample_pose(), play_clip(), play_timeline(), and setters allocate 0 bytes.
class ClassicSpriteAnimTimelinePlayer {
public:
    ClassicSpriteAnimTimelinePlayer() noexcept = default;

    bool load_mod_pack(const ClassicAnimTimelineModPack& pack, std::string* error_out = nullptr);
    bool load_minimal_synthetic_pack();
    void clear() noexcept;

    bool is_loaded() const noexcept { return loaded_; }
    std::size_t sheet_count() const noexcept { return sheets_.size(); }
    std::size_t clip_count() const noexcept { return clips_.size(); }
    std::size_t timeline_count() const noexcept { return timelines_.size(); }

    std::string_view sheet_id(std::size_t index) const noexcept;
    std::string_view clip_id(std::size_t index) const noexcept;
    std::string_view timeline_id(std::size_t index) const noexcept;

    bool play_clip(std::string_view clip_id_sv) noexcept;
    bool play_clip_by_index(std::size_t clip_idx) noexcept;
    bool play_timeline(std::string_view timeline_id_sv) noexcept;
    bool play_timeline_by_index(std::size_t timeline_idx) noexcept;
    void reset_playback() noexcept;

    void set_primary_facing_flip_x(bool flip_x) noexcept;
    void set_secondary_facing_flip_x(bool flip_x) noexcept;
    void set_ball_spin_speed_q12(std::int32_t speed_q12) noexcept;
    void trigger_hitstop(std::uint16_t freeze_ticks) noexcept;
    void clear_hitstop() noexcept;

    // Zero-allocation frame progression and pose evaluation.
    void advance(std::uint32_t delta_ticks = 1u) noexcept;
    ClassicSpriteAnimTimelinePoseSample sample_pose() const noexcept;

private:
    struct CompiledSheet {
        std::string id{};
        std::uint64_t id_hash = 0u;
        std::int32_t width = 0;
        std::int32_t height = 0;
    };

    struct CompiledFrame {
        std::uint16_t sheet_index = 0u;
        std::int32_t x = 0;
        std::int32_t y = 0;
        std::int32_t w = 0;
        std::int32_t h = 0;
        std::uint32_t duration_ticks = 1u;
        std::uint64_t start_tick = 0u;
        std::uint64_t end_tick = 1u;
        std::int32_t anchor_x = 0;
        std::int32_t anchor_y = 0;
        std::int32_t offset_x_q12 = 0;
        std::int32_t offset_y_q12 = 0;
        std::int32_t scale_x_q12 = kClassicAnimTimelineQ12Unity;
        std::int32_t scale_y_q12 = kClassicAnimTimelineQ12Unity;
        std::int32_t opacity_q12 = kClassicAnimTimelineQ12Unity;
        bool flip_x = false;
        ClassicAnimInterpMode interpolation = ClassicAnimInterpMode::linear;
    };

    struct CompiledClip {
        std::string id{};
        std::uint64_t id_hash = 0u;
        std::size_t frame_offset = 0u;
        std::size_t frame_count = 0u;
        std::uint64_t total_duration_ticks = 1u;
        std::uint64_t cycle_ticks = 1u;
        ClassicAnimPlaybackMode playback_mode = ClassicAnimPlaybackMode::loop;
        std::uint16_t ball_spin_ticks_per_phase = 4u;
        std::uint8_t ball_spin_phase_count = 4u;
    };

    struct CompiledBeatMarker {
        ClassicCutInBeatMarkerKind kind = ClassicCutInBeatMarkerKind::duel_clash;
        std::uint32_t trigger_tick = 0u;
        std::uint16_t hitstop_ticks = 0u;
        std::int32_t shake_amplitude_q12 = 0;
        std::int32_t flash_alpha_q12 = 0;
        std::int32_t split_ratio_q12 = 2048;
    };

    struct CompiledTimeline {
        std::string id{};
        std::uint64_t id_hash = 0u;
        ClassicCutInLaneMode lane_mode = ClassicCutInLaneMode::split_screen_duel;
        std::uint32_t total_duration_ticks = 1u;
        std::uint64_t hitstop_ticks_per_cycle = 0u;
        bool loop = false;
        std::uint16_t primary_clip_index = 0u;
        bool has_secondary_clip = false;
        std::uint16_t secondary_clip_index = 0u;
        bool primary_flip_x = false;
        bool secondary_flip_x = false;
        std::int32_t split_divider_q12 = 2048;
        std::int32_t speed_lines_intensity_q12 = 0;
        std::size_t beat_offset = 0u;
        std::size_t beat_count = 0u;
    };

    void advance_non_hitstop_clip(std::size_t clip_idx, std::uint64_t& tick_state, std::uint64_t delta) const noexcept;
    void advance_ball_spin(std::uint64_t delta) noexcept;
    void fire_beats_at_tick(std::size_t timeline_idx, std::uint32_t tick) noexcept;
    ClassicAnimSpritePose sample_clip_pose(std::size_t clip_idx, std::uint64_t clip_tick, bool actor_flip_x) const noexcept;

    bool loaded_ = false;
    std::vector<CompiledSheet> sheets_{};
    std::vector<CompiledFrame> frames_{};
    std::vector<CompiledClip> clips_{};
    std::vector<CompiledBeatMarker> beats_{};
    std::vector<CompiledTimeline> timelines_{};

    bool active_ = false;
    bool timeline_mode_ = false;
    std::uint16_t active_clip_index_ = 0u;
    std::uint16_t active_timeline_index_ = 0u;
    std::uint64_t primary_clip_tick_ = 0u;
    std::uint64_t secondary_clip_tick_ = 0u;
    std::uint32_t timeline_tick_ = 0u;
    bool timeline_completed_ = false;
    bool timeline_at_cycle_start_ = false;
    std::uint16_t hitstop_remaining_ticks_ = 0u;

    bool primary_actor_flip_x_ = false;
    bool secondary_actor_flip_x_ = false;
    std::int32_t ball_spin_speed_q12_ = kClassicAnimTimelineQ12Unity;
    std::uint64_t ball_spin_accum_q12_ = 0u;

    std::uint64_t fired_beats_mask_ = 0u;
    ClassicCutInBeatMarkerKind active_beat_ = ClassicCutInBeatMarkerKind::none;
    ClassicCutInBeatMarkerKind last_triggered_beat_ = ClassicCutInBeatMarkerKind::none;
    std::uint8_t triggered_beat_mask_ = 0u;
    std::uint32_t active_beat_trigger_tick_ = 0u;
    std::uint32_t beat_trigger_count_ = 0u;
    std::int32_t active_beat_shake_q12_ = 0;
    std::int32_t active_beat_flash_q12_ = 0;
    std::int32_t active_beat_split_q12_ = 2048;
};

// Self-check returning single-line valid JSON with "all_checks_passed": true and deterministic "digest".
std::string run_classic_anim_timeline_self_check_json();

} // namespace captain
