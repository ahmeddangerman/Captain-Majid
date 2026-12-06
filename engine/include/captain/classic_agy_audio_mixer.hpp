#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

// Semantic audio catalog covering Classic BGM tracks and polyphonic SFX cues.
// Built-in playback uses an original, non-copyrighted 5-channel NES APU style
// chiptune synthesizer; any cue ID can also be overridden with external RIFF .wav
// files via a JSON audio pack manifest without modifying C++.
enum class ClassicAudioCue : std::uint8_t {
    // Looping BGM tracks (with intro + loop-point support)
    title_theme = 0,
    pre_match_briefing = 1,
    home_possession_bgm = 2,
    away_possession_bgm = 3,
    penalty_area_tension_bgm = 4,
    special_duel_bgm = 5,
    halftime_tactics_bgm = 6,
    victory_result_bgm = 7,
    defeat_result_bgm = 8,
    penalty_shootout_bgm = 9,

    // Polyphonic layered one-shot SFX cues
    menu_cursor = 10,
    menu_confirm = 11,
    menu_cancel = 12,
    referee_whistle_short = 13,
    referee_whistle_long = 14,
    ball_kick_pass = 15,
    ball_kick_shot = 16,
    special_shot_charge = 17,
    special_shot_roar = 18,
    tackle_impact = 19,
    player_blow_away = 20,
    keeper_catch = 21,
    keeper_punch = 22,
    goal_post_clang = 23,
    crowd_goal_cheer = 24,
    text_typewriter_blip = 25
};

inline constexpr std::size_t kClassicBgmCueCount = 10u;
inline constexpr std::size_t kClassicSfxCueCount = 16u;
inline constexpr std::size_t kClassicAudioCueCount = kClassicBgmCueCount + kClassicSfxCueCount;

constexpr bool is_bgm_audio_cue(ClassicAudioCue cue) noexcept {
    return static_cast<std::size_t>(cue) < kClassicBgmCueCount;
}

constexpr bool is_sfx_audio_cue(ClassicAudioCue cue) noexcept {
    const auto idx = static_cast<std::size_t>(cue);
    return idx >= kClassicBgmCueCount && idx < kClassicAudioCueCount;
}

std::string_view classic_audio_cue_id(ClassicAudioCue cue);
std::optional<ClassicAudioCue> parse_classic_audio_cue(std::string_view cue_id) noexcept;
const std::array<ClassicAudioCue, kClassicAudioCueCount>& all_classic_audio_cues() noexcept;

enum class ClassicAudioSourceKind : std::uint8_t {
    builtin_apu_synth = 0,
    external_wav = 1
};

enum class NesPulseDuty : std::uint8_t {
    duty_12_5 = 0,
    duty_25 = 1,
    duty_50 = 2,
    duty_75 = 3
};

struct DecodedWavAudio {
    std::uint32_t sample_rate = 0;
    std::uint16_t source_channels = 0;         // 1 (mono) or 2 (stereo)
    std::uint16_t source_bits_per_sample = 0;  // 8 (PCM), 16 (PCM), or 32 (IEEE float)
    std::size_t frame_count = 0;
    // Normalized interleaved stereo float samples [-1.0f, 1.0f], size == frame_count * 2.
    std::vector<float> stereo_frames{};
};

// Decodes standard RIFF WAVE (PCM8 unsigned, PCM16 signed LE, IEEE Float32 LE; mono or stereo).
// Rejects malformed, truncated, unsupported, or non-finite payloads atomically.
DecodedWavAudio decode_wav_bytes(const std::vector<std::uint8_t>& bytes);
DecodedWavAudio decode_wav_file(const std::filesystem::path& wav_path);

struct ClassicAudioTrackOverrideEntry {
    ClassicAudioCue cue = ClassicAudioCue::title_theme;
    std::string relative_path{};
    std::size_t loop_start_sample = 0;
    std::optional<std::size_t> loop_end_sample{};
    float gain_db = 0.0f;
};

struct ClassicAudioPackManifest {
    std::uint32_t format_version = 1;
    std::string pack_name{};
    std::vector<ClassicAudioTrackOverrideEntry> track_overrides{};
};

// Strictly parses a UTF-8 JSON audio pack manifest. Rejects syntax errors, unknown cue IDs,
// duplicate cue entries, missing paths, unknown entry keys, or invalid numeric bounds.
ClassicAudioPackManifest parse_audio_pack_manifest_json(std::string_view json_text);

// Resolves a relative asset path strictly inside pack_root. Blocks empty strings, control bytes,
// leading '/' or '\\', drive letters / ':' streams, '.' / '..' traversal segments, trailing
// Windows spaces/dots, absolute/root paths, and symlinks resolving outside pack_root.
std::filesystem::path resolve_safe_pack_relative_path(
    const std::filesystem::path& pack_root,
    std::string_view relative_path);

struct ClassicAudioPackInfo {
    std::string pack_name{};
    std::filesystem::path manifest_path{};
    std::vector<ClassicAudioCue> overridden_cues{};
};

struct ClassicAudioTrackInfo {
    ClassicAudioCue cue = ClassicAudioCue::title_theme;
    ClassicAudioSourceKind source = ClassicAudioSourceKind::builtin_apu_synth;
    std::uint32_t sample_rate = 44100;
    std::uint64_t total_samples = 0;      // BGM: intro + loop frames; SFX: total duration frames
    std::uint64_t loop_start_sample = 0;  // 0 for SFX or full-track loops
    std::uint64_t loop_end_sample = 0;    // == total_samples for built-in synth or default WAV end
    float gain_db = 0.0f;
};

struct ClassicAudioConfig {
    std::uint32_t sample_rate = 44100;  // Supported: 44100 or 48000 Hz
    float master_volume = 1.0f;         // 0.0f .. 1.0f
    float bgm_volume = 1.0f;            // 0.0f .. 1.0f
    float sfx_volume = 1.0f;            // 0.0f .. 1.0f
    bool muted = false;
    bool headless_silent = false;       // --no-audio mode: deterministic zero output, zero OS devices
    std::size_t max_sfx_polyphony = 16; // 1 .. 64 simultaneous SFX voices
};

class ClassicAudioMixer {
public:
    explicit ClassicAudioMixer(const ClassicAudioConfig& config = {});
    ~ClassicAudioMixer();

    ClassicAudioMixer(const ClassicAudioMixer&) = delete;
    ClassicAudioMixer& operator=(const ClassicAudioMixer&) = delete;
    ClassicAudioMixer(ClassicAudioMixer&&) noexcept;
    ClassicAudioMixer& operator=(ClassicAudioMixer&&) noexcept;

    const ClassicAudioConfig& config() const noexcept;
    std::uint32_t sample_rate() const noexcept;

    // Independent gain and mute/headless controls (validate finite [0.0f, 1.0f] atomically).
    void set_master_volume(float volume);
    void set_bgm_volume(float volume);
    void set_sfx_volume(float volume);
    void set_muted(bool muted) noexcept;
    void set_headless_silent(bool headless_silent) noexcept;

    float master_volume() const noexcept;
    float bgm_volume() const noexcept;
    float sfx_volume() const noexcept;
    bool is_muted() const noexcept;
    bool is_headless_silent() const noexcept;

    // External audio pack loader (atomic: any validation/IO error leaves active state untouched).
    void load_audio_pack(const std::filesystem::path& manifest_json_path);
    void load_audio_pack_from_directory(const std::filesystem::path& pack_directory);
    void clear_audio_pack() noexcept;
    bool has_override(ClassicAudioCue cue) const noexcept;
    std::optional<ClassicAudioPackInfo> loaded_pack_info() const;
    ClassicAudioTrackInfo track_info(ClassicAudioCue cue) const;

    // Looping BGM playback with intro + loop-point support & smooth equal-power crossfade.
    void play_bgm(ClassicAudioCue bgm_track, std::uint32_t crossfade_ms = 0u);
    void stop_bgm(std::uint32_t fade_out_ms = 0u);
    std::optional<ClassicAudioCue> current_bgm() const noexcept;
    bool is_bgm_crossfading() const noexcept;
    std::uint64_t bgm_position_samples() const noexcept;
    std::uint64_t bgm_loop_count() const noexcept;

    // Polyphonic layered one-shot SFX playback.
    void play_sfx(ClassicAudioCue sfx_cue, float pan = 0.0f, float gain_scale = 1.0f);
    void stop_all_sfx() noexcept;
    std::size_t active_sfx_count() const noexcept;

    // Resets active BGM/SFX voices and synthesizer state while keeping config and loaded audio pack.
    void reset() noexcept;

    // Generates frame_count interleaved stereo int16_t PCM frames [L0, R0, L1, R1, ...],
    // ready for direct submission to Windows WASAPI / waveOut or SDL_QueueAudio.
    void render_frames(std::int16_t* interleaved_stereo_out, std::size_t frame_count);
    std::vector<std::int16_t> render_frames(std::size_t frame_count);

    friend struct ClassicAudioPackSelfCheckAccess;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct ClassicAudioPackSelfCheckReport {
    std::size_t total_cue_count = 0;
    std::size_t bgm_cue_count = 0;
    std::size_t sfx_cue_count = 0;
    std::size_t custom_wav_cue_count = 0;
    std::size_t synth_fallback_cue_count = 0;
    std::size_t unresolved_cue_count = 0;
    std::uint32_t sample_rate = 44100;
    std::uint16_t peak_pcm_abs = 0;
    bool peak_limit_valid = true;
    bool deterministic_pcm_match = true;
    std::uint64_t pcm_digest = 0;
    std::string pack_name{};
};

ClassicAudioPackSelfCheckReport run_classic_audio_pack_self_check(
    const ClassicAudioMixer& mixer,
    std::size_t test_frames = 512u);

std::string format_classic_audio_pack_self_check_json(
    const ClassicAudioPackSelfCheckReport& report);

} // namespace captain
