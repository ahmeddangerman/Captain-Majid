#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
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

    // Custom pack override-priority metadata integration.
    void set_custom_pack_override_metadata(const CustomPackBgmOverrideMetadata& metadata) noexcept;
    const CustomPackBgmOverrideMetadata& custom_pack_override_metadata() const noexcept { return custom_pack_meta_; }
    bool is_overridden_by_custom_pack() const noexcept;
    void set_yield_to_custom_pack(bool yield) noexcept { yield_to_custom_pack_ = yield; }
    bool yields_to_custom_pack() const noexcept { return yield_to_custom_pack_; }

    // Playback state inspection.
    bool is_playing() const noexcept { return active_deck_.active || fading_deck_.active; }
    bool is_crossfading() const noexcept { return crossfade_total_samples_ > 0u && crossfade_pos_samples_ < crossfade_total_samples_; }
    ClassicChiptuneTheme current_theme() const noexcept { return active_deck_.theme; }
    std::uint16_t current_step_index() const noexcept { return active_deck_.step_index; }
    std::uint64_t loop_count() const noexcept { return active_deck_.loop_count; }
    std::uint64_t samples_rendered() const noexcept { return active_deck_.samples_rendered; }

    ChiptuneThemeInfo theme_info(ClassicChiptuneTheme theme) const noexcept;

    // Hot render path: renders `frame_count` mono 16-bit PCM samples at `sample_rate_`.
    // Guaranteed zero heap allocations (allocs == 0), deterministic fixed-point integer math,
    // and strict |pcm| <= 32767 saturation clamping.
    void render_pcm_frames(std::int16_t* mono_pcm_out, std::size_t frame_count) noexcept;

private:
    std::int32_t step_deck_sample(detail::SequencerDeck& deck) noexcept;
    std::uint16_t step_duck_envelope_sample() noexcept;

    std::uint32_t sample_rate_ = kClassicChiptuneSampleRate;
    detail::SequencerDeck active_deck_{};
    detail::SequencerDeck fading_deck_{};
    std::uint32_t crossfade_pos_samples_ = 0u;
    std::uint32_t crossfade_total_samples_ = 0u;

    std::uint16_t master_gain_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t duck_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t duck_env_q12_ = kClassicChiptuneUnityQ12;
    std::uint16_t duck_env_target_q12_ = kClassicChiptuneUnityQ12;
    std::uint32_t duck_hold_remaining_ = 0u;
    std::uint32_t duck_release_pos_ = 0u;
    std::uint32_t duck_release_total_ = 0u;

    CustomPackBgmOverrideMetadata custom_pack_meta_{};
    bool yield_to_custom_pack_ = false;
};

} // namespace captain
