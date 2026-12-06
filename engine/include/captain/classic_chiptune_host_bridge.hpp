#pragma once

#include "captain/classic_chiptune_sequencer.hpp"

#include <cstddef>
#include <cstdint>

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

// Read-only simulation/phase snapshot passed once per video/logic frame to the audio bridge.
struct ClassicHostAudioFrameInput {
    std::uint8_t stage_number = 1u;      // 1..34
    std::uint8_t period = 1u;            // 1=1H, 2=2H, 3=ET1, 4=ET2, 5=PK
    std::uint16_t clock_seconds_remaining = 180u;
    ClassicHostMatchFlowState flow_state = ClassicHostMatchFlowState::title;
    bool paused = false;
    bool is_sudden_death = false;
    bool is_boss_or_rival_match = false;
    std::int8_t goal_diff = 0;           // home - away
    std::uint32_t event_mask = 0u;       // optional bitmask of ClassicHostAudioEventKind bits
};

struct ClassicHostAudioBridgeStatus {
    ClassicChiptuneTheme active_bgm_theme = ClassicChiptuneTheme::title_theme;
    BgmPlaybackSource bgm_source = BgmPlaybackSource::builtin_chiptune_sequencer;
    bool bgm_overridden_by_custom_pack = false;
    bool paused = false;
    bool urgency_active = false;
    bool urgency_ramping = false;
    std::uint16_t tempo_scale_q12 = kClassicChiptuneUnityQ12;
    std::uint16_t effective_duck_q12 = kClassicChiptuneUnityQ12;
    ClassicCrowdEnvelopeKind active_crowd = ClassicCrowdEnvelopeKind::off;
    bool stinger_active = false;
    std::uint8_t active_sfx_count = 0u;
    std::uint64_t sync_tick_count = 0u;
};

// Zero-alloc runtime audio-director bridge connecting Classic simulation/phase state
// to ClassicChiptuneSequencer (BGM director, crossfades, urgency tempo ramps, crowd swells,
// musical stingers, SFX one-shots, pause-with-fade, and per-theme custom-pack BGM muting).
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

    // Gain, crowd, pause-fade, and urgency-ramp tuning.
    void set_master_gain_q12(std::uint16_t gain_q12) noexcept;
    void set_sfx_gain_q12(std::uint16_t gain_q12) noexcept;
    void set_crowd_gain_percent(std::uint8_t percent) noexcept;
    void set_auto_crowd_enabled(bool enabled) noexcept { auto_crowd_enabled_ = enabled; }
    bool auto_crowd_enabled() const noexcept { return auto_crowd_enabled_; }
    void set_pause_fade_ms(std::uint32_t fade_ms) noexcept;
    void set_urgency_ramp_frames(std::uint32_t ramp_frames) noexcept { urgency_ramp_frames_ = ramp_frames; }

    // Synchronizes BGM director, urgency tempo ramp, pause fade, crowd envelope, and any
    // event_mask triggers from a read-only frame snapshot. Guaranteed zero heap allocations.
    ClassicHostAudioBridgeStatus sync_simulation_state(const ClassicHostAudioFrameInput& input) noexcept;

    // Dispatches an individual gameplay/UI audio cue (SFX, stinger, crowd swell). Zero-alloc.
    void dispatch_event(ClassicHostAudioEventKind event) noexcept;

    // Renders mono 16-bit PCM frames (BGM + SFX + Stinger + Crowd) with |pcm| <= 32767 and allocs == 0.
    void render_pcm_frames(std::int16_t* mono_pcm_out, std::size_t frame_count) noexcept;

    ClassicHostAudioBridgeStatus status() const noexcept;
    const ClassicChiptuneSequencer& sequencer() const noexcept { return sequencer_; }
    ClassicChiptuneSequencer& sequencer() noexcept { return sequencer_; }

private:
    ClassicChiptuneSequencer sequencer_{kClassicChiptuneSampleRate};
    bool has_synced_ = false;
    bool auto_crowd_enabled_ = true;
    bool last_paused_ = false;
    bool last_urgency_active_ = false;
    ClassicHostMatchFlowState last_flow_state_ = ClassicHostMatchFlowState::title;
    ClassicBgmMatchPhase last_bgm_phase_ = ClassicBgmMatchPhase::title_screen;
    std::uint16_t last_target_tempo_q12_ = kClassicChiptuneUnityQ12;
    std::uint32_t pause_fade_ms_ = 60u;
    std::uint32_t urgency_ramp_frames_ = 11025u; // ~250 ms smooth urgency ramp
    std::uint64_t sync_tick_count_ = 0u;
};

} // namespace captain
