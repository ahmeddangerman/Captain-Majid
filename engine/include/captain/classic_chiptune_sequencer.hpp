#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace captain {

// 12 distinct, seamless-looping Captain Tsubasa II style classic chiptune themes.
enum class ClassicChiptuneTheme : std::uint8_t {
    title_theme = 0u,
    password_menu = 1u,
    sao_paulo_match = 2u,
    japan_youth_match = 3u,
    world_youth_match = 4u,
    brazil_final_match = 5u,
    rival_duel_tension = 6u,
    special_shot_climax = 7u,
    halftime_tactics = 8u,
    victory_fanfare = 9u,
    defeat_reflect = 10u,
    penalty_shootout = 11u
};

inline constexpr std::size_t kClassicChiptuneThemeCount = 12u;
inline constexpr std::uint32_t kClassicChiptuneSampleRate = 44100u;
inline constexpr std::uint16_t kClassicChiptuneUnityQ12 = 4096u;
inline constexpr std::int16_t kClassicChiptuneMaxAbsPcm = 32767;

// Returns the canonical snake_case identifier for a theme.
std::string_view classic_chiptune_theme_id(ClassicChiptuneTheme theme) noexcept;

// Parses a canonical theme identifier; returns std::nullopt on unknown input.
std::optional<ClassicChiptuneTheme> parse_classic_chiptune_theme(std::string_view id) noexcept;

// Returns the ordered array of all 12 built-in themes.
const std::array<ClassicChiptuneTheme, kClassicChiptuneThemeCount>& all_classic_chiptune_themes() noexcept;

constexpr std::uint32_t classic_chiptune_theme_mask_bit(ClassicChiptuneTheme theme) noexcept {
    const std::uint32_t idx = static_cast<std::uint32_t>(theme);
    return (idx < kClassicChiptuneThemeCount) ? (1u << idx) : 0u;
}

inline constexpr std::uint32_t kClassicChiptuneAllThemesMask = (1u << kClassicChiptuneThemeCount) - 1u;

// NES APU pulse wave duty cycle modes.
enum class ChiptunePulseDuty : std::uint8_t {
    duty_12_5 = 0u,
    duty_25 = 1u,
    duty_50 = 2u,
    duty_75 = 3u
};

// Percussion drum archetypes synthesized on the 15-bit LFSR noise channel.
enum class ChiptuneDrumKind : std::uint8_t {
    none = 0u,
    kick = 1u,
    snare = 2u,
    hat_closed = 3u,
    hat_open = 4u,
    crash = 5u,
    rim = 6u,
    metal_buzz = 7u
};

// External mod / audio pack override precedence metadata.
enum class ClassicBgmSourceFormat : std::uint8_t {
    builtin_chiptune = 0u,
    custom_wav = 1u,
    custom_ogg = 2u
};

struct CustomPackBgmOverrideMetadata {
    bool pack_loaded = false;
    bool pack_enabled = true;
    bool theme_has_override = false;
    bool allow_custom_bgm_overrides = true;
    ClassicBgmSourceFormat override_format = ClassicBgmSourceFormat::builtin_chiptune;
    std::int32_t pack_priority = 0;
    std::uint32_t custom_pack_track_mask = 0u; // Optional per-theme override bitmask (1u << theme)
};

enum class BgmPlaybackSource : std::uint8_t {
    builtin_chiptune_sequencer = 0u,
    custom_pack_wav = 1u,
    custom_pack_ogg = 2u
};

struct BgmSourceResolution {
    bool use_custom_pack = false;
    BgmPlaybackSource source = BgmPlaybackSource::builtin_chiptune_sequencer;
    std::int32_t effective_priority = 0;
};

// Returns true when an external mod WAV/OGG pack should take precedence over the built-in chiptune.
bool should_use_custom_pack_bgm(const CustomPackBgmOverrideMetadata& metadata) noexcept;
bool should_use_custom_pack_bgm(
    ClassicChiptuneTheme theme,
    const CustomPackBgmOverrideMetadata& metadata) noexcept;
bool should_use_custom_pack_bgm(
    bool custom_pack_loaded,
    bool theme_has_override,
    ClassicBgmSourceFormat format = ClassicBgmSourceFormat::custom_wav,
    bool allow_overrides = true) noexcept;

// Resolves effective BGM playback source and priority for a given theme and pack metadata.
BgmSourceResolution resolve_bgm_playback_source(
    ClassicChiptuneTheme theme,
    const CustomPackBgmOverrideMetadata& metadata) noexcept;

// Metadata describing a single theme's timing and seamless loop structure.
struct ChiptuneThemeInfo {
    ClassicChiptuneTheme theme = ClassicChiptuneTheme::title_theme;
    std::string_view id{};
    std::uint32_t sample_rate = kClassicChiptuneSampleRate;
    std::uint32_t samples_per_step = 0u;
    std::uint16_t step_count = 0u;
    std::uint16_t loop_start_step = 0u;
    std::uint64_t intro_samples = 0u;
    std::uint64_t loop_samples = 0u;
    std::uint64_t total_samples = 0u;
};

// Deterministic 64-bit FNV-1a digest over little-endian mono 16-bit PCM samples.
std::uint64_t fnv1a_64_pcm(const std::int16_t* samples, std::size_t sample_count) noexcept;

// Clamps any 32-bit sample strictly into [-32767, +32767] (|pcm| <= 32767).
std::int16_t clamp_chiptune_pcm_i16(std::int32_t sample) noexcept;

// Per-channel diagnostic mute/solo bitmask flags for the 4 NES APU channels.
enum class ChiptuneChannelMask : std::uint8_t {
    none = 0u,
    pulse1 = 1u << 0u,
    pulse2 = 1u << 1u,
    triangle = 1u << 2u,
    noise = 1u << 3u,
    all = 0x0Fu
};

inline constexpr std::uint8_t kChiptuneChannelMaskAll = 0x0Fu;

constexpr std::uint8_t chiptune_channel_bit(ChiptuneChannelMask ch) noexcept {
    return static_cast<std::uint8_t>(ch) & kChiptuneChannelMaskAll;
}

// Match phases for the 34-stage & match-phase Classic Music Director.
enum class ClassicBgmMatchPhase : std::uint8_t {
    title_screen = 0u,
    password_menu = 1u,
    kickoff_or_field_play = 2u,
    rival_duel = 3u,
    special_shot = 4u,
    halftime_tactics = 5u,
    extra_time = 6u,
    penalty_shootout = 7u,
    victory_result = 8u,
    defeat_result = 9u
};

struct ClassicBgmDirectorContext {
    std::uint8_t stage_number = 1u; // 1..34 (1-6 Sao Paulo, 7-15 Japan Youth, 16-33 World Youth, 34 Brazil Final)
    ClassicBgmMatchPhase phase = ClassicBgmMatchPhase::kickoff_or_field_play;
    std::uint16_t clock_seconds_remaining = 180u;
    bool is_second_half_or_late = false;
    bool is_sudden_death = false;
    bool is_boss_or_rival_match = false;
    std::int8_t goal_diff = 0;
};

struct ClassicBgmDirectorDecision {
    ClassicChiptuneTheme theme = ClassicChiptuneTheme::sao_paulo_match;
    std::uint16_t tempo_scale_q12 = kClassicChiptuneUnityQ12; // 4096 = 1.0x; >4096 = faster urgency tempo
    std::uint32_t recommended_crossfade_ms = 200u;
    bool urgency_active = false;
    bool stage_valid = true;
};

// Pure deterministic zero-alloc 34-stage & match-phase BGM theme + urgency tempo director.
ClassicBgmDirectorDecision select_classic_bgm_theme_for_context(
    const ClassicBgmDirectorContext& context) noexcept;

struct ChiptuneChannelTelemetry {
    bool active = false;
    bool audible = false;
    std::uint32_t freq_hz_q4 = 0u;
    std::uint8_t volume_0_15 = 0u;
    std::uint8_t duty_or_mode = 0u;
};

struct ChiptuneVoiceTelemetrySnapshot {
    bool playing = false;
    bool crossfading = false;
    bool overridden_by_custom_pack = false;
    ClassicChiptuneTheme active_theme = ClassicChiptuneTheme::title_theme;
    ClassicChiptuneTheme fading_theme = ClassicChiptuneTheme::title_theme;
    std::uint16_t step_index = 0u;
    std::uint16_t step_count = 0u;
    std::uint64_t loop_count = 0u;
    std::uint64_t samples_rendered = 0u;
    std::uint16_t tempo_scale_q12 = kClassicChiptuneUnityQ12;
    std::uint16_t effective_duck_q12 = kClassicChiptuneUnityQ12;
    std::uint16_t master_gain_q12 = kClassicChiptuneUnityQ12;
    std::uint8_t mute_mask = 0u;
    std::uint8_t solo_mask = 0u;
    std::uint8_t effective_channel_mask = kChiptuneChannelMaskAll;
    std::uint8_t active_sfx_count = 0u;
    ChiptuneChannelTelemetry pulse1{};
    ChiptuneChannelTelemetry pulse2{};
    ChiptuneChannelTelemetry triangle{};
    ChiptuneChannelTelemetry noise{};
};

// 16 distinct NES-style chiptune SFX cues mixed cleanly over BGM with auto Q12 ducking.
enum class ClassicChiptuneSfxCue : std::uint8_t {
    cursor = 0u,
    confirm = 1u,
    cancel = 2u,
    whistle_short = 3u,
    whistle_long = 4u,
    dribble = 5u,
    pass = 6u,
    tackle_clash = 7u,
    special_charge = 8u,
    shot_launch = 9u,
    keeper_catch = 10u,
    keeper_dive = 11u,
    goal_roar = 12u,
    post_clang = 13u,
    trophy_fanfare = 14u,
    menu_error = 15u
};

inline constexpr std::size_t kClassicChiptuneSfxCueCount = 16u;
inline constexpr std::size_t kClassicChiptuneMaxSfxPolyphony = 8u;

std::string_view classic_chiptune_sfx_id(ClassicChiptuneSfxCue cue) noexcept;
std::optional<ClassicChiptuneSfxCue> parse_classic_chiptune_sfx(std::string_view id) noexcept;
const std::array<ClassicChiptuneSfxCue, kClassicChiptuneSfxCueCount>& all_classic_chiptune_sfx_cues() noexcept;

struct ChiptuneSfxDuckProfile {
    std::uint16_t duck_target_q12 = kClassicChiptuneUnityQ12;
    std::uint32_t hold_ms = 0u;
    std::uint32_t release_ms = 120u;
};

ChiptuneSfxDuckProfile chiptune_sfx_duck_profile(ClassicChiptuneSfxCue cue) noexcept;

// Deterministic JSON manifest listing all 12 themes, 16 SFX cues, channel layout, and 34-stage arc mappings.
std::string export_chiptune_manifest_json(std::uint32_t sample_rate = kClassicChiptuneSampleRate);

// 6 brief match-moment polyphonic chiptune musical stingers that duck BGM and restore cleanly.
enum class ClassicChiptuneStinger : std::uint8_t {
    goal_sting = 0u,
    whistle_break = 1u,
    level_up_jingle = 2u,
    stage_clear_chime = 3u,
    password_valid_chime = 4u,
    rival_intro_sting = 5u
};

inline constexpr std::size_t kClassicChiptuneStingerCount = 6u;

std::string_view classic_chiptune_stinger_id(ClassicChiptuneStinger stinger) noexcept;
std::optional<ClassicChiptuneStinger> parse_classic_chiptune_stinger(std::string_view id) noexcept;
const std::array<ClassicChiptuneStinger, kClassicChiptuneStingerCount>& all_classic_chiptune_stingers() noexcept;

// Ambient stadium crowd envelope archetypes synthesized from band-limited LFSR noise + swell curve.
enum class ClassicCrowdEnvelopeKind : std::uint8_t {
    off = 0u,
    idle_murmur = 1u,
    kickoff_buzz = 2u,
    near_shot_gasp = 3u,
    goal_swell = 4u,
    penalty_tension = 5u
};

inline constexpr std::size_t kClassicCrowdEnvelopeCount = 6u;
std::string_view classic_crowd_envelope_id(ClassicCrowdEnvelopeKind kind) noexcept;

// Standard 44-byte RIFF/WAVE PCM16 mono header serializer (atomic on overflow/invalid rate, zero-alloc).
inline constexpr std::size_t kWavPcm16HeaderBytes = 44u;

bool encode_wav_pcm16_mono_header(
    std::uint8_t (&header_out)[kWavPcm16HeaderBytes],
    std::uint32_t sample_rate,
    std::size_t sample_count) noexcept;

bool encode_wav_pcm16_mono_header(
    std::array<std::uint8_t, kWavPcm16HeaderBytes>& header_out,
    std::uint32_t sample_rate,
    std::size_t sample_count) noexcept;

namespace detail {

struct PulseChannelState {
    bool active = false;
    ChiptunePulseDuty duty = ChiptunePulseDuty::duty_50;
    std::uint32_t phase = 0u;
    std::uint32_t freq_q4 = 0u;
    std::uint32_t phase_inc = 0u;
    std::uint16_t vol_q8 = 0u;
    std::uint16_t decay_q8 = 0u;
    std::uint16_t sustain_q8 = 0u;
    std::int32_t sweep_q4 = 0;
    std::uint8_t vibrato_q4 = 0u;
    std::uint8_t vibrato_phase = 0u;
};

struct TriangleChannelState {
    bool gated = false;
    std::uint32_t phase = 0u;
    std::uint32_t freq_q4 = 0u;
    std::uint32_t phase_inc = 0u;
    std::int32_t sweep_q4 = 0;
    std::uint16_t declick_q8 = 0u;
};

struct NoiseChannelState {
    bool active = false;
    bool short_mode = false;
    std::uint8_t period_index = 4u;
    std::uint16_t lfsr = 1u;
    std::uint32_t cycle_accum = 0u;
    std::uint16_t vol_q8 = 0u;
    std::uint16_t decay_q8 = 0u;
    std::uint16_t sustain_q8 = 0u;
};

struct SequencerDeck {
    bool active = false;
    ClassicChiptuneTheme theme = ClassicChiptuneTheme::title_theme;
    std::uint32_t samples_per_step = 0u;
    std::uint16_t step_count = 0u;
    std::uint16_t loop_start_step = 0u;
    std::uint16_t step_index = 0u;
    std::uint32_t sample_in_step = 0u;
    std::uint32_t tick_accum = 0u;
    std::uint64_t loop_count = 0u;
    std::uint64_t samples_rendered = 0u;
    PulseChannelState p1{};
    PulseChannelState p2{};
    TriangleChannelState tri{};
    NoiseChannelState noise{};
};

struct SfxVoiceSlot {
    bool active = false;
    ClassicChiptuneSfxCue cue = ClassicChiptuneSfxCue::cursor;
    std::uint32_t order = 0u;
    std::uint16_t frame_index = 0u;
    std::uint16_t frame_count = 0u;
    std::uint32_t sample_in_frame = 0u;
    std::uint32_t samples_per_frame = 735u;
    std::uint32_t tick_accum = 0u;
    std::uint16_t gain_q12 = kClassicChiptuneUnityQ12;
    PulseChannelState p1{};
    PulseChannelState p2{};
    TriangleChannelState tri{};
    NoiseChannelState noise{};
};

struct CrowdEnvelopeState {
    ClassicCrowdEnvelopeKind kind = ClassicCrowdEnvelopeKind::off;
    std::uint32_t lfsr = 0x5A3C1975u;
    std::int32_t lp1 = 0;
    std::int32_t hp_state = 0;
    std::uint32_t env_sample_pos = 0u;
    std::uint32_t env_duration_samples = 0u;
    std::uint32_t lfo_phase = 0u;
    std::uint16_t env_gain_q12 = 0u;
};

struct StingerVoiceState {
    bool active = false;
    ClassicChiptuneStinger stinger = ClassicChiptuneStinger::goal_sting;
    std::uint16_t step_index = 0u;
    std::uint16_t step_count = 0u;
    std::uint32_t sample_in_step = 0u;
    std::uint32_t samples_per_step = 0u;
    std::uint32_t tick_accum = 0u;
    std::uint16_t gain_q12 = kClassicChiptuneUnityQ12;
    PulseChannelState p1{};
    PulseChannelState p2{};
    TriangleChannelState tri{};
    NoiseChannelState noise{};
};

} // namespace detail

// Pure C++17 deterministic 4-channel NES-style chiptune sequencer (2x Pulse + Triangle + LFSR Noise).
// Strict POD-friendly internal layout: zero heap allocations on construction, theme switching,
// crossfade transitions, ducking updates, and render_pcm_frames().
class ClassicChiptuneSequencer {
public:
    explicit ClassicChiptuneSequencer(std::uint32_t sample_rate = kClassicChiptuneSampleRate) noexcept;

    bool set_sample_rate(std::uint32_t sample_rate) noexcept;
    std::uint32_t sample_rate() const noexcept { return sample_rate_; }

    // Starts playing a theme immediately from step 0 with deterministic fixed-seed oscillator state.
    void play_theme(ClassicChiptuneTheme theme) noexcept;

    // Smooth equal-power crossfade from the currently playing theme to `theme` over `crossfade_ms`.
    // When `crossfade_ms == 0` or no theme is currently active, switches immediately.
    void crossfade_to(ClassicChiptuneTheme theme, std::uint32_t crossfade_ms) noexcept;

    // Stops playback immediately (or smoothly fades out when fade_out_ms > 0).
    void stop(std::uint32_t fade_out_ms = 0u) noexcept;

    // Resets all active voices, crossfade state, and ducking back to initial defaults.
    void reset() noexcept;

    // BGM ducking factor in Q12 [0..4096] (4096 = 1.0x full gain, 0 = silent) or float [0.0f..1.0f].
    void set_duck_factor_q12(std::uint16_t duck_q12) noexcept;
    void set_duck_factor(float duck_factor) noexcept;
    std::uint16_t duck_factor_q12() const noexcept { return duck_q12_; }

    // Timed ducking envelope: holds `target_q12` for `hold_ms`, then smoothly releases to 4096 over `release_ms`.
    void trigger_duck_envelope(
        std::uint16_t target_q12,
        std::uint32_t hold_ms,
        std::uint32_t release_ms) noexcept;
    std::uint16_t effective_duck_factor_q12() const noexcept;

    // Master output gain in Q12 [0..4096] or float [0.0f..1.0f].
    void set_master_gain_q12(std::uint16_t gain_q12) noexcept;
    void set_master_gain(float gain) noexcept;
    std::uint16_t master_gain_q12() const noexcept { return master_gain_q12_; }

    // Tempo modulation in Q12 [2048..8192] (4096 = 1.0x nominal; >4096 = faster urgency).
    void set_tempo_scale_q12(std::uint16_t tempo_q12) noexcept;
    std::uint16_t tempo_scale_q12() const noexcept { return tempo_scale_q12_; }

    // Smoothly ramps tempo_scale_q12 from its current value to `target_tempo_q12` over `ramp_frames` samples.
    void trigger_urgency_ramp(
        std::uint32_t ramp_frames,
        std::uint16_t target_tempo_q12 = 4710u) noexcept;
    bool is_tempo_ramping() const noexcept {
        return tempo_ramp_total_frames_ > 0u && tempo_ramp_pos_frames_ < tempo_ramp_total_frames_;
    }

    // Ambient stadium crowd envelope controls (0..100% or Q12 0..4096, zero-alloc).
    void set_crowd_envelope(ClassicCrowdEnvelopeKind kind, std::uint32_t duration_ms = 0u) noexcept;
    ClassicCrowdEnvelopeKind crowd_envelope() const noexcept { return crowd_.kind; }
    void set_crowd_gain_percent(std::uint8_t percent) noexcept;
    void set_crowd_gain_q12(std::uint16_t gain_q12) noexcept;
    std::uint16_t crowd_gain_q12() const noexcept { return crowd_gain_q12_; }

    // Applies the 34-stage & match-phase director decision zero-alloc (theme crossfade + urgency tempo).
    ClassicBgmDirectorDecision apply_director_context(const ClassicBgmDirectorContext& context) noexcept;

    // Per-channel diagnostic mute/solo masks (Pulse1=1, Pulse2=2, Triangle=4, Noise=8).
    void set_channel_mute_mask(std::uint8_t mute_mask) noexcept;
    void set_channel_muted(ChiptuneChannelMask channel, bool muted) noexcept;
    std::uint8_t channel_mute_mask() const noexcept { return channel_mute_mask_; }

    void set_channel_solo_mask(std::uint8_t solo_mask) noexcept;
    void set_channel_solo(ChiptuneChannelMask channel, bool solo) noexcept;
    std::uint8_t channel_solo_mask() const noexcept { return channel_solo_mask_; }

    std::uint8_t effective_channel_mask() const noexcept;

    // Zero-alloc voice & sequencer telemetry snapshot.
    ChiptuneVoiceTelemetrySnapshot voice_telemetry() const noexcept;

    // Custom pack override-priority metadata integration (including per-theme bitmask).
    void set_custom_pack_override_metadata(const CustomPackBgmOverrideMetadata& metadata) noexcept;
    const CustomPackBgmOverrideMetadata& custom_pack_override_metadata() const noexcept { return custom_pack_meta_; }
    void set_custom_pack_track_mask(std::uint32_t mask) noexcept;
    std::uint32_t custom_pack_track_mask() const noexcept { return custom_pack_meta_.custom_pack_track_mask; }
    void set_theme_custom_pack_override(ClassicChiptuneTheme theme, bool overridden) noexcept;
    bool is_theme_overridden_by_custom_pack(ClassicChiptuneTheme theme) const noexcept;
    bool is_overridden_by_custom_pack() const noexcept;
    void set_yield_to_custom_pack(bool yield) noexcept { yield_to_custom_pack_ = yield; }
    bool yields_to_custom_pack() const noexcept { return yield_to_custom_pack_; }

    // Smooth pause-with-fade envelope freezing BGM phase cleanly once faded out.
    void set_paused_with_fade(bool paused, std::uint32_t fade_ms = 60u) noexcept;
    bool is_paused() const noexcept { return paused_; }
    bool is_pause_fading() const noexcept {
        return pause_fade_total_ > 0u && pause_fade_pos_ < pause_fade_total_;
    }
    std::uint16_t pause_gain_q12() const noexcept { return pause_gain_q12_; }

    // Playback state inspection.
    bool is_playing() const noexcept { return active_deck_.active || fading_deck_.active; }
    bool is_crossfading() const noexcept { return crossfade_total_samples_ > 0u && crossfade_pos_samples_ < crossfade_total_samples_; }
    ClassicChiptuneTheme current_theme() const noexcept { return active_deck_.theme; }
    std::uint16_t current_step_index() const noexcept { return active_deck_.step_index; }
    std::uint64_t loop_count() const noexcept { return active_deck_.loop_count; }
    std::uint64_t samples_rendered() const noexcept { return active_deck_.samples_rendered; }

    ChiptuneThemeInfo theme_info(ClassicChiptuneTheme theme) const noexcept;

    // Hot render path: renders `frame_count` mono 16-bit PCM samples at `sample_rate_` (BGM only).
    // Guaranteed zero heap allocations (allocs == 0), deterministic fixed-point integer math,
    // and strict |pcm| <= 32767 saturation clamping.
    void render_pcm_frames(std::int16_t* mono_pcm_out, std::size_t frame_count) noexcept;

    // Polyphonic 16-cue SFX overlay synthesizer (zero-alloc, deterministic fixed-point DSP).
    void trigger_sfx(
        ClassicChiptuneSfxCue cue,
        std::uint16_t gain_q12 = kClassicChiptuneUnityQ12,
        bool auto_duck = true) noexcept;
    void stop_all_sfx() noexcept;
    std::size_t active_sfx_count() const noexcept;
    void set_sfx_gain_q12(std::uint16_t gain_q12) noexcept;
    void set_sfx_gain(float gain) noexcept;
    std::uint16_t sfx_gain_q12() const noexcept { return sfx_gain_q12_; }

    // Hot combined render path: mixes active 4-channel BGM (with Q12 ducking), up to 8
    // simultaneous SFX voices, match-moment musical stinger, and crowd envelope.
    void render_bgm_and_sfx_pcm_frames(std::int16_t* mono_pcm_out, std::size_t frame_count) noexcept;

    // 6 brief match-moment polyphonic musical stingers (duck BGM cleanly & restore on finish).
    void trigger_stinger(
        ClassicChiptuneStinger stinger,
        std::uint16_t gain_q12 = kClassicChiptuneUnityQ12,
        bool auto_duck = true) noexcept;
    void stop_stinger() noexcept;
    bool is_stinger_active() const noexcept { return stinger_.active; }
    ClassicChiptuneStinger current_stinger() const noexcept { return stinger_.stinger; }

private:
    std::int32_t step_deck_sample(detail::SequencerDeck& deck) noexcept;
    std::int32_t step_sfx_voice_sample(detail::SfxVoiceSlot& slot) noexcept;
    std::int32_t step_stinger_sample() noexcept;
    std::int32_t step_crowd_sample() noexcept;
    std::int32_t step_bgm_mixed_sample() noexcept;
    void step_tempo_ramp_sample() noexcept;
    std::uint16_t step_pause_fade_sample() noexcept;
    std::uint16_t step_duck_envelope_sample() noexcept;

    std::uint32_t sample_rate_ = kClassicChiptuneSampleRate;
    detail::SequencerDeck active_deck_{};
    detail::SequencerDeck fading_deck_{};
    std::array<detail::SfxVoiceSlot, kClassicChiptuneMaxSfxPolyphony> sfx_voices_{};
    detail::StingerVoiceState stinger_{};
    detail::CrowdEnvelopeState crowd_{};
    std::uint32_t sfx_trigger_seq_ = 0u;
    std::uint32_t crossfade_pos_samples_ = 0u;
    std::uint32_t crossfade_total_samples_ = 0u;

    std::uint16_t master_gain_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t sfx_gain_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t crowd_gain_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t tempo_scale_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t tempo_ramp_start_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t tempo_ramp_target_q12_ = kClassicChiptuneUnityQ12;
    std::uint32_t tempo_ramp_pos_frames_ = 0u;
    std::uint32_t tempo_ramp_total_frames_ = 0u;
    std::uint16_t duck_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t duck_env_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t duck_env_target_q12_ = kClassicChiptuneUnityQ12;
    std::uint32_t duck_hold_remaining_ = 0u;
    std::uint32_t duck_release_pos_ = 0u;
    std::uint32_t duck_release_total_ = 0u;

    bool paused_ = false;
    std::uint16_t pause_gain_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t pause_fade_start_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t pause_fade_target_q12_ = kClassicChiptuneUnityQ12;
    std::uint32_t pause_fade_pos_ = 0u;
    std::uint32_t pause_fade_total_ = 0u;

    std::uint8_t channel_mute_mask_ = 0u;
    std::uint8_t channel_solo_mask_ = 0u;

    CustomPackBgmOverrideMetadata custom_pack_meta_{};
    bool yield_to_custom_pack_ = false;
};

} // namespace captain
