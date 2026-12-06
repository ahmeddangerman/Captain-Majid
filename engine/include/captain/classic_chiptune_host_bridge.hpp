#pragma once

#include "captain/classic_chiptune_sequencer.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace captain {

// High-level match flow state consumed from Classic simulation/host controllers.
enum class ClassicHostMatchFlowState : std::uint8_t {
    title = 0u,
    password_menu = 1u,
    kickoff = 2u,
    field_play = 3u,
    rival_duel = 4u,
    special_shot_cinematic = 5u,
    halftime_tactics = 6u,
    extra_time = 7u,
    penalty_shootout = 8u,
    victory_result = 9u,
    defeat_result = 10u
};

// Replay Theater scrub/slow-motion mixing mode.
enum class ClassicReplayScrubMode : std::uint8_t {
    normal = 0u,
    slow_mo = 1u,
    pause_scrub = 2u
};

std::string_view classic_replay_scrub_mode_id(ClassicReplayScrubMode mode) noexcept;

// Discrete gameplay & UI audio event cues dispatched through ClassicChiptuneHostBridge.
enum class ClassicHostAudioEventKind : std::uint8_t {
    none = 0u,
    menu_cursor = 1u,
    menu_confirm = 2u,
    menu_cancel = 3u,
    menu_error = 4u,
    password_valid = 5u,
    whistle_kickoff = 6u,
    whistle_halftime = 7u,
    whistle_fulltime = 8u,
    dribble_step = 9u,
    pass_kick = 10u,
    tackle_clash = 11u,
    special_shot_charge = 12u,
    special_shot_launch = 13u,
    keeper_catch = 14u,
    keeper_dive = 15u,
    near_shot_miss = 16u,
    goal_scored = 17u,
    goal_post_clang = 18u,
    level_up = 19u,
    stage_clear = 20u,
    rival_intro = 21u
};

inline constexpr std::size_t kClassicHostAudioEventCount = 22u;

constexpr std::uint32_t classic_host_audio_event_bit(ClassicHostAudioEventKind ev) noexcept {
    const std::uint32_t idx = static_cast<std::uint32_t>(ev);
    return (idx > 0u && idx < 32u) ? (1u << idx) : 0u;
}

// Maps standard mod audio_pack cue names ("bgm_title", "bgm_password", "bgm_sao_paulo",
// "bgm_japan_youth", "bgm_world_youth", "bgm_brazil_final", "bgm_rival_duel",
// "bgm_special_shot", "bgm_halftime", "bgm_victory", "bgm_defeat", "bgm_penalty")
// cleanly onto ClassicChiptuneTheme & bitmask. Atomic on null/unknown names.
std::optional<ClassicChiptuneTheme> parse_custom_pack_bgm_cue_name(std::string_view cue_name) noexcept;

bool build_custom_pack_track_mask_from_cue_names(
    const char* const* cue_names,
    std::size_t count,
    std::uint32_t& mask_out) noexcept;

bool build_custom_pack_track_mask_from_cue_names(
    const std::string_view* cue_names,
    std::size_t count,
    std::uint32_t& mask_out) noexcept;

// Read-only simulation/phase snapshot passed once per video/logic frame to the audio bridge.
struct ClassicHostAudioFrameInput {
    std::uint8_t stage_number = 1u;      // 1..34
    std::uint8_t period = 1u;            // 1=1H, 2=2H, 3=ET1, 4=ET2, 5=PK
    std::uint16_t clock_seconds_remaining = 180u;
    ClassicHostMatchFlowState flow_state = ClassicHostMatchFlowState::title;
    ClassicReplayScrubMode scrub_mode = ClassicReplayScrubMode::normal;
    bool paused = false;
    bool is_sudden_death = false;
    bool is_boss_or_rival_match = false;
    std::int8_t goal_diff = 0;           // home - away
    std::uint32_t event_mask = 0u;       // optional bitmask of ClassicHostAudioEventKind bits
};

struct ClassicHostAudioBridgeStatus {
    ClassicChiptuneTheme active_bgm_theme = ClassicChiptuneTheme::title_theme;
    BgmPlaybackSource bgm_source = BgmPlaybackSource::builtin_chiptune_sequencer;
    ClassicReplayScrubMode scrub_mode = ClassicReplayScrubMode::normal;
    bool bgm_overridden_by_custom_pack = false;
    bool paused = false;
    bool urgency_active = false;
    bool urgency_ramping = false;
    std::uint16_t tempo_scale_q12 = kClassicChiptuneUnityQ12;
    std::uint16_t effective_duck_q12 = kClassicChiptuneUnityQ12;
    std::uint8_t master_gain_percent = 100u;
    std::uint8_t bgm_gain_percent = 100u;
    std::uint8_t sfx_gain_percent = 100u;
    std::uint8_t crowd_gain_percent = 100u;
    std::uint8_t stinger_gain_percent = 100u;
    ClassicCrowdEnvelopeKind active_crowd = ClassicCrowdEnvelopeKind::off;
    bool stinger_active = false;
    std::uint8_t active_sfx_count = 0u;
    std::uint32_t custom_pack_track_mask = 0u;
    std::uint64_t sync_tick_count = 0u;
};

// Zero-alloc fixed-buffer deterministic telemetry JSON serializer (atomic on insufficient capacity).
bool export_audio_bridge_status_json(
    const ClassicHostAudioBridgeStatus& status,
    char* out_buf,
    std::size_t out_capacity,
    std::size_t* out_written = nullptr) noexcept;

std::string export_audio_bridge_status_json(const ClassicHostAudioBridgeStatus& status);

// Zero-alloc runtime audio-director bridge connecting Classic simulation/phase state
// to ClassicChiptuneSequencer (BGM director, crossfades, urgency tempo ramps, crowd swells,
// musical stingers, SFX one-shots, pause-with-fade, slow-mo/pause scrub, percentage gain
// mixers, and per-theme custom-pack BGM muting).
class ClassicChiptuneHostBridge {
public:
    explicit ClassicChiptuneHostBridge(std::uint32_t sample_rate = kClassicChiptuneSampleRate) noexcept;

    void reset() noexcept;
    bool set_sample_rate(std::uint32_t sample_rate) noexcept;
    std::uint32_t sample_rate() const noexcept { return sequencer_.sample_rate(); }

    // Custom mod-pack override metadata & selective per-theme bitmask.
    // When custom WAV/OGG overrides the active theme, synthesized BGM yields cleanly while
    // SFX, crowd swells, and stingers continue rendering.
    void set_custom_pack_override_metadata(const CustomPackBgmOverrideMetadata& metadata) noexcept;
    void set_custom_pack_track_mask(
        std::uint32_t track_mask,
        bool pack_loaded = true,
        ClassicBgmSourceFormat format = ClassicBgmSourceFormat::custom_wav) noexcept;
    void clear_custom_pack() noexcept;
    BgmSourceResolution current_bgm_source_resolution() const noexcept;

    // Independent percentage gain mixers (0..100%).
    void set_master_gain_percent(std::uint8_t percent) noexcept;
    void set_bgm_gain_percent(std::uint8_t percent) noexcept;
    void set_sfx_gain_percent(std::uint8_t percent) noexcept;
    void set_crowd_gain_percent(std::uint8_t percent) noexcept;
    void set_stinger_gain_percent(std::uint8_t percent) noexcept;
    void set_channel_mix_percentages(
        std::uint8_t master_pct,
        std::uint8_t bgm_pct,
        std::uint8_t sfx_pct,
        std::uint8_t crowd_pct,
        std::uint8_t stinger_pct) noexcept;

    std::uint8_t master_gain_percent() const noexcept { return master_gain_percent_; }
    std::uint8_t bgm_gain_percent() const noexcept { return bgm_gain_percent_; }
    std::uint8_t sfx_gain_percent() const noexcept { return sfx_gain_percent_; }
    std::uint8_t crowd_gain_percent() const noexcept { return crowd_gain_percent_; }
    std::uint8_t stinger_gain_percent() const noexcept { return stinger_gain_percent_; }

    // Legacy Q12 gain helpers (kept synced with percentage mixers).
    void set_master_gain_q12(std::uint16_t gain_q12) noexcept;
    void set_sfx_gain_q12(std::uint16_t gain_q12) noexcept;

    // Replay Theater scrub/slow-mo mixing mode.
    void set_scrub_mode(ClassicReplayScrubMode mode) noexcept;
    ClassicReplayScrubMode scrub_mode() const noexcept { return scrub_mode_; }

    void set_auto_crowd_enabled(bool enabled) noexcept { auto_crowd_enabled_ = enabled; }
    bool auto_crowd_enabled() const noexcept { return auto_crowd_enabled_; }
    void set_pause_fade_ms(std::uint32_t fade_ms) noexcept;
    void set_urgency_ramp_frames(std::uint32_t ramp_frames) noexcept { urgency_ramp_frames_ = ramp_frames; }

    // Synchronizes BGM director, urgency tempo ramp, scrub mode, pause fade, crowd envelope, and any
    // event_mask triggers from a read-only frame snapshot. Guaranteed zero heap allocations.
    ClassicHostAudioBridgeStatus sync_simulation_state(const ClassicHostAudioFrameInput& input) noexcept;

    // Dispatches an individual gameplay/UI audio cue (SFX, stinger, crowd swell). Zero-alloc.
    void dispatch_event(ClassicHostAudioEventKind event) noexcept;

    // Renders mono 16-bit PCM frames (BGM + SFX + Stinger + Crowd) with |pcm| <= 32767 and allocs == 0.
    void render_pcm_frames(std::int16_t* mono_pcm_out, std::size_t frame_count) noexcept;

    ClassicHostAudioBridgeStatus status() const noexcept;
    bool export_status_json(
        char* out_buf,
        std::size_t out_capacity,
        std::size_t* out_written = nullptr) const noexcept;

    const ClassicChiptuneSequencer& sequencer() const noexcept { return sequencer_; }
    ClassicChiptuneSequencer& sequencer() noexcept { return sequencer_; }

private:
    ClassicChiptuneSequencer sequencer_{kClassicChiptuneSampleRate};
    bool has_synced_ = false;
    bool auto_crowd_enabled_ = true;
    bool last_effective_paused_ = false;
    bool last_urgency_active_ = false;
    ClassicHostMatchFlowState last_flow_state_ = ClassicHostMatchFlowState::title;
    ClassicBgmMatchPhase last_bgm_phase_ = ClassicBgmMatchPhase::title_screen;
    ClassicReplayScrubMode scrub_mode_ = ClassicReplayScrubMode::normal;
    std::uint8_t master_gain_percent_ = 100u;
    std::uint8_t bgm_gain_percent_ = 100u;
    std::uint8_t sfx_gain_percent_ = 100u;
    std::uint8_t crowd_gain_percent_ = 100u;
    std::uint8_t stinger_gain_percent_ = 100u;
    std::uint16_t last_target_tempo_q12_ = kClassicChiptuneUnityQ12;
    std::uint32_t pause_fade_ms_ = 60u;
    std::uint32_t urgency_ramp_frames_ = 11025u;
    std::uint64_t sync_tick_count_ = 0u;
};

} // namespace captain
