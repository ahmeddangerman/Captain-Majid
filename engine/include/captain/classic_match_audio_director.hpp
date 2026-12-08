#pragma once

#include "captain/classic_match_weather_cycle.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

inline constexpr std::uint32_t kAudioDirectorDefaultSampleRate = 44100u;
inline constexpr std::int32_t kAudioDirectorUnityQ12 = 4096;
inline constexpr std::size_t kAudioDirectorMaxSfxSlots = 12u;
inline constexpr std::size_t kAudioDirectorMaxAmbienceChannels = 4u;
inline constexpr std::size_t kAudioDirectorCueNameCapacity = 64u;
inline constexpr std::size_t kMaxAudioDirectorModJsonBytes = 65536u;

// Gameplay match events routed onto fixed-capacity polyphonic mixer slots.
enum class MatchAudioEventKind : std::uint8_t {
    kickoff_whistle = 0u,
    halftime_whistle = 1u,
    full_time_whistle = 2u,
    pass_kick = 3u,
    shot_kick = 4u,
    special_shot_sting = 5u,
    tackle_impact = 6u,
    block_deflect = 7u,
    keeper_save = 8u,
    keeper_punch = 9u,
    post_hit = 10u,
    crowd_swell = 11u,
    goal_roar = 12u,
    dribble_beat = 13u,
    duel_tension_sting = 14u,
    special_shot_charge = 15u,
    special_shot_launch = 16u,
    keeper_dive = 17u,
    goal_fanfare = 18u,
    halftime_jingle = 19u,
    victory_sting = 20u,
    defeat_sting = 21u
};

inline constexpr std::size_t kMatchAudioEventCount = 22u;
inline constexpr std::size_t kWeatherAmbientSfxCueCount = 5u;

// 4-channel NES chiptune BGM states covering match phases & all 34 campaign stages.
enum class MatchAudioBgmState : std::uint8_t {
    none = 0u,
    title = 1u,
    password_menu = 2u,
    sao_paulo_match = 3u,
    japan_youth_match = 4u,
    world_youth_match = 5u,
    brazil_final_match = 6u,
    rival_duel = 7u,
    special_shot_climax = 8u,
    halftime = 9u,
    extra_time = 10u,
    penalty_shootout = 11u,
    victory = 12u,
    defeat = 13u,
    stage34_world_final_ending = 14u
};

inline constexpr std::size_t kMatchAudioBgmStateCount = 15u;

struct MatchAudioCampaignContext {
    std::uint8_t stage_number = 1u; // 1..34
    MatchAudioBgmState phase = MatchAudioBgmState::none;
    bool is_second_half = false;
    bool is_extra_time = false;
    bool is_penalty_shootout = false;
    bool is_duel = false;
    bool is_special_shot = false;
    bool is_halftime = false;
    bool is_match_finished = false;
    bool home_won = false;
    bool campaign_ending = false; // true after Stage 34 World Final victory
};

// Audio output device hot-plug / disconnect-and-reopen state machine.
enum class AudioDeviceState : std::uint8_t {
    ready = 0u,
    disconnected = 1u,
    recovering = 2u,
    fallback_silent = 3u
};

enum class AudioTriggerStatus : std::uint8_t {
    triggered = 0u,
    stole_lower_priority_slot = 1u,
    rejected_cooldown = 2u,
    rejected_priority_full = 3u,
    rejected_zero_gain = 4u
};

enum class AudioEnvelopeStage : std::uint8_t {
    idle = 0u,
    attack = 1u,
    hold = 2u,
    release = 3u
};

std::string_view to_string(MatchAudioEventKind event) noexcept;
bool parse_match_audio_event_kind(std::string_view name, MatchAudioEventKind& out_event) noexcept;
const std::array<MatchAudioEventKind, kMatchAudioEventCount>& all_match_audio_events() noexcept;

std::string_view to_string(MatchAudioBgmState state) noexcept;
bool parse_match_audio_bgm_state(std::string_view name, MatchAudioBgmState& out_state) noexcept;
const std::array<MatchAudioBgmState, kMatchAudioBgmStateCount>& all_match_audio_bgm_states() noexcept;
MatchAudioBgmState resolve_match_audio_bgm_state(const MatchAudioCampaignContext& ctx) noexcept;

std::string_view to_string(AudioDeviceState state) noexcept;
bool parse_audio_device_state(std::string_view name, AudioDeviceState& out_state) noexcept;

std::string_view weather_ambient_sfx_cue_name(WeatherAmbientSfxCue cue) noexcept;
bool parse_weather_ambient_sfx_cue(std::string_view name, WeatherAmbientSfxCue& out_cue) noexcept;
const std::array<WeatherAmbientSfxCue, kWeatherAmbientSfxCueCount>& all_weather_ambient_cues() noexcept;

// Q12 fixed-point gain helper (4096 == 1.0x, symmetric half-up rounding).
std::int32_t apply_audio_q12_gain(std::int32_t sample, std::uint16_t gain_q12) noexcept;
std::int16_t clamp_audio_pcm_i16(std::int32_t sample) noexcept;

// Data-driven JSON override structs (load-time / authoring layer).
struct ClassicAudioEventCueOverride {
    MatchAudioEventKind event = MatchAudioEventKind::kickoff_whistle;
    std::optional<std::string> cue_name{};
    std::optional<std::uint8_t> priority{};
    std::optional<std::uint16_t> gain_q12{};
    std::optional<std::uint16_t> duck_target_q12{};
    std::optional<std::uint32_t> cooldown_ms{};
    std::optional<std::uint16_t> attack_ms{};
    std::optional<std::uint16_t> hold_ms{};
    std::optional<std::uint16_t> release_ms{};
    std::optional<std::uint16_t> synth_freq_hz{};
    std::optional<std::uint16_t> duration_ms{};
    std::optional<std::int16_t> default_pan_q8{};
};

struct ClassicWeatherAmbienceOverride {
    WeatherAmbientSfxCue cue = WeatherAmbientSfxCue::none;
    std::optional<std::string> cue_name{};
    std::optional<std::uint16_t> target_gain_q12{};
    std::optional<std::uint16_t> fade_in_ms{};
    std::optional<std::uint16_t> fade_out_ms{};
    std::optional<std::uint8_t> priority{};
    std::optional<std::uint16_t> thunder_interval_ms{};
};

struct ClassicAudioDirectorModConfig {
    std::uint32_t schema_version = 1u;
    std::string pack_id{};
    std::optional<std::uint16_t> master_gain_q12{};
    std::optional<std::uint16_t> sfx_bus_gain_q12{};
    std::optional<std::uint16_t> ambience_bus_gain_q12{};
    std::optional<std::uint16_t> bgm_duck_floor_q12{};
    std::optional<std::uint16_t> bgm_bus_gain_q12{};
    std::vector<ClassicAudioEventCueOverride> event_overrides{};
    std::vector<ClassicWeatherAmbienceOverride> weather_overrides{};
};

// Atomic JSON parser & serializer for audio director mod packs.
// On error, out_config is left completely untouched and error_out is populated.
bool parse_classic_audio_director_mod_json(
    std::string_view json_utf8,
    ClassicAudioDirectorModConfig& out_config,
    std::string* error_out = nullptr);

std::string serialize_classic_audio_director_mod_json(
    const ClassicAudioDirectorModConfig& config);

// Runtime resolved fixed-capacity cue configs (zero heap allocations).
struct ResolvedEventCueConfig {
    MatchAudioEventKind event = MatchAudioEventKind::kickoff_whistle;
    std::uint8_t priority = 100u;
    std::uint16_t gain_q12 = 4096u;
    std::uint16_t duck_target_q12 = 4096u;
    std::uint16_t attack_ms = 5u;
    std::uint16_t hold_ms = 80u;
    std::uint16_t release_ms = 80u;
    std::uint16_t synth_freq_hz = 440u;
    std::uint16_t duration_ms = 165u;
    std::int16_t default_pan_q8 = 0;
    std::uint32_t cooldown_ms = 60u;
    std::array<char, kAudioDirectorCueNameCapacity> cue_name{};
};

struct ResolvedWeatherAmbienceConfig {
    WeatherAmbientSfxCue cue = WeatherAmbientSfxCue::none;
    std::uint8_t priority = 20u;
    std::uint16_t target_gain_q12 = 0u;
    std::uint16_t fade_in_ms = 350u;
    std::uint16_t fade_out_ms = 400u;
    std::uint16_t thunder_interval_ms = 0u;
    std::array<char, kAudioDirectorCueNameCapacity> cue_name{};
};

struct AudioTriggerOptions {
    std::uint16_t gain_scale_q12 = 4096u;
    std::optional<std::int16_t> pan_q8_override{};
    bool bypass_cooldown = false;
};

struct AudioDeviceRecoveryConfig {
    std::uint32_t reopen_backoff_ms = 50u;
    std::uint32_t max_reopen_attempts = 4u;
    std::uint32_t recovery_fade_in_ms = 10u;
    bool start_disconnected = false;
};

using AudioDeviceReopenCallback = bool (*)(void* user_data, std::uint32_t sample_rate) noexcept;

struct AudioDirectorSlotSnapshot {
    bool active = false;
    MatchAudioEventKind event = MatchAudioEventKind::kickoff_whistle;
    AudioEnvelopeStage envelope_stage = AudioEnvelopeStage::idle;
    std::uint8_t priority = 0u;
    std::uint16_t env_gain_q12 = 0u;
    std::uint16_t ducked_gain_q12 = 0u;
    std::int16_t pan_q8 = 0;
    std::uint32_t sequence_id = 0u;
};

struct AudioDirectorSnapshot {
    AudioDeviceState device_state = AudioDeviceState::ready;
    WeatherAmbientSfxCue active_weather_cue = WeatherAmbientSfxCue::none;
    std::uint32_t sample_rate = kAudioDirectorDefaultSampleRate;
    std::uint8_t active_sfx_slots = 0u;
    std::uint8_t active_ambience_channels = 0u;
    std::uint16_t master_gain_q12 = 4096u;
    std::uint16_t sfx_bus_gain_q12 = 4096u;
    std::uint16_t ambience_bus_gain_q12 = 4096u;
    std::uint16_t ambience_duck_q12 = 4096u;
    std::uint16_t bgm_duck_q12 = 4096u;
    std::uint16_t device_output_gain_q12 = 4096u;
    std::uint32_t disconnect_count = 0u;
    std::uint32_t reopen_attempt_count = 0u;
    std::uint32_t recovery_success_count = 0u;
    std::uint32_t consecutive_reopen_failures = 0u;
    std::uint32_t last_device_error_code = 0u;
    std::uint64_t triggered_count = 0u;
    std::uint64_t stolen_slot_count = 0u;
    std::uint64_t rejected_cooldown_count = 0u;
    std::uint64_t rejected_priority_count = 0u;
    std::uint64_t frames_rendered = 0u;
    std::uint64_t ticks_elapsed = 0u;
    MatchAudioBgmState active_bgm_state = MatchAudioBgmState::none;
    bool bgm_playing = false;
    bool bgm_crossfading = false;
    bool mute_fading = false;
    std::uint16_t bgm_bus_gain_q12 = 4096u;
    std::uint16_t effective_master_gain_q12 = 4096u;
    std::uint16_t mute_fade_gain_q12 = 4096u;
    std::uint16_t bgm_tempo_scale_q12 = 4096u;
};

// Fixed-capacity, zero-heap-allocation in-match SFX & dynamic weather ambience cue router.
class ClassicMatchAudioDirector {
public:
    explicit ClassicMatchAudioDirector(
        std::uint32_t sample_rate = kAudioDirectorDefaultSampleRate,
        const AudioDeviceRecoveryConfig& recovery_cfg = {}) noexcept;

    void reset() noexcept;
    bool set_sample_rate(std::uint32_t sample_rate) noexcept;
    std::uint32_t sample_rate() const noexcept { return sample_rate_; }

    // Load-time mod pack application (copies into fixed-capacity tables).
    void apply_mod_config(const ClassicAudioDirectorModConfig& config) noexcept;
    void clear_mod_config() noexcept;

    // Master & bus gain controls (Q12 [0..4096]).
    void set_master_gain_q12(std::uint16_t gain_q12) noexcept;
    void set_sfx_bus_gain_q12(std::uint16_t gain_q12) noexcept;
    void set_ambience_bus_gain_q12(std::uint16_t gain_q12) noexcept;
    void set_bgm_bus_gain_q12(std::uint16_t gain_q12) noexcept;
    void set_bgm_duck_floor_q12(std::uint16_t floor_q12) noexcept;
    void set_master_gain_smooth_q12(std::uint16_t gain_q12, std::uint32_t ramp_ms = 12u) noexcept;
    void set_sfx_bus_gain_smooth_q12(std::uint16_t gain_q12, std::uint32_t ramp_ms = 12u) noexcept;
    void set_ambience_bus_gain_smooth_q12(std::uint16_t gain_q12, std::uint32_t ramp_ms = 12u) noexcept;
    void set_bgm_bus_gain_smooth_q12(std::uint16_t gain_q12, std::uint32_t ramp_ms = 12u) noexcept;
    void set_muted(bool muted) noexcept;
    void set_muted_with_fade(bool muted, std::uint32_t fade_ms = 15u) noexcept;
    void set_headless_silent(bool headless_silent) noexcept { headless_silent_ = headless_silent; }

    bool is_muted() const noexcept { return muted_; }
    bool is_mute_fading() const noexcept {
        return mute_fade_total_samples_ > 0u && mute_fade_pos_samples_ < mute_fade_total_samples_;
    }
    std::uint16_t mute_fade_gain_q12() const noexcept { return mute_fade_gain_q12_; }
    bool is_headless_silent() const noexcept { return headless_silent_; }

    // 4-channel NES chiptune BGM & campaign state transitions (zero-alloc).
    void set_bgm_state(MatchAudioBgmState state, std::uint32_t crossfade_ms = 180u) noexcept;
    MatchAudioBgmState sync_campaign_state(
        const MatchAudioCampaignContext& ctx,
        std::uint32_t crossfade_ms = 180u) noexcept;
    void stop_bgm(std::uint32_t fade_out_ms = 120u) noexcept;
    void set_bgm_tempo_scale_q12(std::uint16_t tempo_q12) noexcept;
    MatchAudioBgmState active_bgm_state() const noexcept { return bgm_active_deck_.state; }
    bool is_bgm_playing() const noexcept { return bgm_active_deck_.active || bgm_fading_deck_.active; }
    bool is_bgm_crossfading() const noexcept {
        return bgm_crossfade_total_samples_ > 0u && bgm_crossfade_pos_samples_ < bgm_crossfade_total_samples_;
    }

    // Audio-device hot-plug / disconnect-and-reopen state machine (zero-alloc).
    void set_recovery_config(const AudioDeviceRecoveryConfig& cfg) noexcept;
    void set_device_reopen_callback(AudioDeviceReopenCallback fn, void* user_data = nullptr) noexcept;
    void notify_device_disconnected(std::uint32_t error_code = 0u) noexcept;
    bool attempt_device_reopen() noexcept;
    void notify_device_reopened() noexcept;
    void notify_device_reopen_failed(std::uint32_t error_code = 0u) noexcept;
    void notify_device_arrived() noexcept;
    AudioDeviceState device_state() const noexcept { return device_state_; }

    // Hot-path APIs (STRICTLY ZERO HEAP ALLOCATIONS).
    void tick(std::uint32_t elapsed_ms) noexcept;

    AudioTriggerStatus trigger_event(
        MatchAudioEventKind event,
        const AudioTriggerOptions& options = {}) noexcept;

    void sync_weather_ambience(
        WeatherAmbientSfxCue cue,
        std::uint16_t intensity_q12 = kAudioDirectorUnityQ12) noexcept;

    void sync_weather_ambience(
        const ClassicWeatherCycleSample& sample) noexcept;

    void render_mix_frame(
        std::int16_t* interleaved_stereo_out,
        std::size_t frame_count) noexcept;

    // Inspection helpers (zero-alloc).
    std::uint8_t active_sfx_count() const noexcept;
    std::uint8_t active_ambience_count() const noexcept;
    std::uint16_t bgm_duck_gain_q12() const noexcept { return bgm_duck_q12_; }
    std::uint16_t ambience_duck_gain_q12() const noexcept { return ambience_duck_q12_; }
    WeatherAmbientSfxCue active_weather_cue() const noexcept { return active_weather_cue_; }
    const ResolvedEventCueConfig& resolved_event_config(MatchAudioEventKind event) const noexcept;
    const ResolvedWeatherAmbienceConfig& resolved_weather_config(WeatherAmbientSfxCue cue) const noexcept;
    AudioDirectorSlotSnapshot slot_snapshot(std::size_t slot_index) const noexcept;
    AudioDirectorSnapshot snapshot() const noexcept;

private:
    struct SfxMixerSlot {
        bool active = false;
        MatchAudioEventKind event = MatchAudioEventKind::kickoff_whistle;
        AudioEnvelopeStage stage = AudioEnvelopeStage::idle;
        std::uint8_t priority = 0u;
        std::uint16_t base_gain_q12 = 0u;
        std::uint16_t duck_target_q12 = kAudioDirectorUnityQ12;
        std::uint16_t env_gain_q12 = 0u;
        std::uint16_t last_ducked_gain_q12 = 0u;
        std::uint16_t synth_freq_hz = 440u;
        std::int16_t pan_q8 = 0;
        std::uint16_t lfsr = 0xACE1u;
        std::uint16_t reserved = 0u;
        std::uint32_t sequence_id = 0u;
        std::uint32_t osc_phase = 0u;
        std::uint32_t osc2_phase = 0u;
        std::uint32_t tri_phase = 0u;
        std::uint32_t noise_accum = 0u;
        std::uint32_t attack_samples = 0u;
        std::uint32_t hold_samples = 0u;
        std::uint32_t release_samples = 0u;
        std::uint32_t stage_sample_pos = 0u;
    };

    struct BgmDeckState {
        bool active = false;
        MatchAudioBgmState state = MatchAudioBgmState::none;
        std::uint8_t p1_vol_q4 = 0u;
        std::uint8_t p2_vol_q4 = 0u;
        std::uint16_t step_index = 0u;
        std::uint16_t step_count = 64u;
        std::uint16_t loop_start_step = 0u;
        std::uint16_t lfsr = 1u;
        std::uint16_t noise_vol_q4 = 0u;
        std::uint16_t tri_declick_q8 = 0u;
        std::uint32_t p1_phase = 0u;
        std::uint32_t p1_inc = 0u;
        std::uint32_t p2_phase = 0u;
        std::uint32_t p2_inc = 0u;
        std::uint32_t tri_phase = 0u;
        std::uint32_t tri_inc = 0u;
        std::uint32_t noise_accum = 0u;
        std::uint32_t sample_in_step = 0u;
        std::uint32_t samples_per_step = 0u;
        std::uint32_t tick_accum = 0u;
        std::uint8_t p1_duty = 2u;
        std::uint8_t p2_duty = 1u;
        std::uint8_t p1_sustain = 4u;
        std::uint8_t p2_sustain = 2u;
        std::uint8_t noise_period = 4u;
        bool noise_short = false;
        bool tri_gated = false;
        std::uint8_t vib_phase = 0u;
    };

    struct GainRamper {
        std::uint16_t current_q12 = kAudioDirectorUnityQ12;
        std::uint16_t start_q12 = kAudioDirectorUnityQ12;
        std::uint16_t target_q12 = kAudioDirectorUnityQ12;
        std::uint16_t slew_step_q12 = 16u;
        std::uint32_t pos_samples = 0u;
        std::uint32_t total_samples = 0u;
    };

    struct AmbienceChannel {
        bool active = false;
        WeatherAmbientSfxCue cue = WeatherAmbientSfxCue::none;
        std::uint16_t start_gain_q12 = 0u;
        std::uint16_t current_gain_q12 = 0u;
        std::uint16_t target_gain_q12 = 0u;
        std::uint32_t ramp_pos_samples = 0u;
        std::uint32_t ramp_total_samples = 0u;
        std::uint32_t sample_accum = 0u;
        std::uint32_t thunder_timer_samples = 0u;
        std::uint32_t thunder_env_samples = 0u;
        std::uint32_t lfsr = 0x5A3C1975u;
        std::int32_t lp_state = 0;
    };

    void load_default_configs() noexcept;
    std::uint32_t ms_to_samples(std::uint32_t ms) const noexcept;
    void advance_cooldowns_samples(std::uint32_t samples) noexcept;
    void step_envelopes_and_ducking_one_sample(
        std::int32_t& out_l,
        std::int32_t& out_r,
        bool synthesize_audio) noexcept;
    void step_device_state_machine(std::uint32_t elapsed_ms) noexcept;

    std::int32_t synthesize_sfx_slot_4ch(SfxMixerSlot& slot) noexcept;
    void init_bgm_deck(BgmDeckState& deck, MatchAudioBgmState state) noexcept;
    void trigger_bgm_deck_step(BgmDeckState& deck) noexcept;
    std::int32_t step_bgm_deck_sample(BgmDeckState& deck) noexcept;
    std::int32_t step_bgm_mixed_sample() noexcept;
    static std::uint16_t step_gain_ramper(GainRamper& r) noexcept;

    std::uint32_t sample_rate_ = kAudioDirectorDefaultSampleRate;
    std::array<ResolvedEventCueConfig, kMatchAudioEventCount> event_configs_{};
    std::array<ResolvedWeatherAmbienceConfig, kWeatherAmbientSfxCueCount> weather_configs_{};
    std::array<SfxMixerSlot, kAudioDirectorMaxSfxSlots> sfx_slots_{};
    std::array<AmbienceChannel, kAudioDirectorMaxAmbienceChannels> ambience_channels_{};
    std::array<std::uint32_t, kMatchAudioEventCount> cooldown_remaining_samples_{};
    std::array<std::uint32_t, kMatchAudioEventCount> cooldown_tick_credit_samples_{};
    BgmDeckState bgm_active_deck_{};
    BgmDeckState bgm_fading_deck_{};
    std::uint32_t bgm_crossfade_pos_samples_ = 0u;
    std::uint32_t bgm_crossfade_total_samples_ = 0u;
    std::uint16_t bgm_tempo_scale_q12_ = kAudioDirectorUnityQ12;

    AudioDeviceRecoveryConfig recovery_cfg_{};
    AudioDeviceReopenCallback reopen_cb_ = nullptr;
    void* reopen_user_data_ = nullptr;
    AudioDeviceState device_state_ = AudioDeviceState::ready;
    std::uint32_t reopen_backoff_remaining_ms_ = 0u;
    std::uint32_t consecutive_reopen_failures_ = 0u;
    std::uint32_t disconnect_count_ = 0u;
    std::uint32_t reopen_attempt_count_ = 0u;
    std::uint32_t recovery_success_count_ = 0u;
    std::uint32_t last_device_error_code_ = 0u;

    std::uint16_t master_gain_q12_ = kAudioDirectorUnityQ12;
    std::uint16_t sfx_bus_gain_q12_ = kAudioDirectorUnityQ12;
    std::uint16_t ambience_bus_gain_q12_ = kAudioDirectorUnityQ12;
    std::uint16_t bgm_bus_gain_q12_ = kAudioDirectorUnityQ12;
    std::uint16_t bgm_duck_floor_q12_ = 1638u;
    std::uint16_t ambience_duck_q12_ = kAudioDirectorUnityQ12;
    std::uint16_t bgm_duck_q12_ = kAudioDirectorUnityQ12;
    std::uint16_t device_output_gain_q12_ = kAudioDirectorUnityQ12;
    std::uint32_t device_fade_pos_samples_ = 0u;
    std::uint32_t device_fade_total_samples_ = 0u;
    GainRamper master_ramp_{};
    GainRamper sfx_bus_ramp_{};
    GainRamper ambience_bus_ramp_{};
    GainRamper bgm_bus_ramp_{};
    std::uint16_t mute_fade_gain_q12_ = kAudioDirectorUnityQ12;
    std::uint16_t mute_fade_start_q12_ = kAudioDirectorUnityQ12;
    std::uint16_t mute_fade_target_q12_ = kAudioDirectorUnityQ12;
    std::uint32_t mute_fade_pos_samples_ = 0u;
    std::uint32_t mute_fade_total_samples_ = 0u;
    bool mute_pending_ = false;
    bool muted_ = false;
    bool headless_silent_ = false;

    WeatherAmbientSfxCue active_weather_cue_ = WeatherAmbientSfxCue::none;
    std::uint16_t weather_intensity_q12_ = kAudioDirectorUnityQ12;
    std::uint32_t next_sequence_id_ = 1u;
    std::uint64_t triggered_count_ = 0u;
    std::uint64_t stolen_slot_count_ = 0u;
    std::uint64_t rejected_cooldown_count_ = 0u;
    std::uint64_t rejected_priority_count_ = 0u;
    std::uint64_t frames_rendered_ = 0u;
    std::uint64_t ticks_elapsed_ = 0u;
};

static_assert(sizeof(ClassicMatchAudioDirector) <= 4096u,
              "ClassicMatchAudioDirector must remain compact for Win32/analyze stack safety");

// Self-check exported for classic_host_self_checks integration.
std::string run_classic_audio_director_self_check_json();

} // namespace captain
