#include "captain/classic_agy_audio_mixer.hpp"
#include "../src/classic_host_audio.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace captain;

int g_assertions = 0;

void fail(const std::string& msg, int line) {
    throw std::runtime_error("Assertion failed at line " + std::to_string(line) + ": " + msg);
}

#define CHECK(cond)                                                     \
    do {                                                                \
        ++g_assertions;                                                 \
        if (!(cond)) {                                                  \
            fail(#cond, __LINE__);                                      \
        }                                                               \
    } while (false)

#define CHECK_THROWS(expr)                                              \
    do {                                                                \
        ++g_assertions;                                                 \
        bool threw = false;                                             \
        try {                                                           \
            (void)(expr);                                               \
        } catch (const std::invalid_argument&) {                        \
            threw = true;                                               \
        }                                                               \
        if (!threw) {                                                   \
            fail(std::string("Expected std::invalid_argument: ") + #expr, __LINE__); \
        }                                                               \
    } while (false)

void append_le16(std::vector<std::uint8_t>& buf, std::uint16_t v) {
    buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void append_le32(std::vector<std::uint8_t>& buf, std::uint32_t v) {
    buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
}

void append_tag(std::vector<std::uint8_t>& buf, const char (&tag)[5]) {
    for (std::size_t i = 0u; i < 4u; ++i) {
        buf.push_back(static_cast<std::uint8_t>(tag[i]));
    }
}

void write_le32_at(std::vector<std::uint8_t>& buf, std::size_t offset, std::uint32_t v) {
    buf[offset] = static_cast<std::uint8_t>(v & 0xFFu);
    buf[offset + 1u] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
    buf[offset + 2u] = static_cast<std::uint8_t>((v >> 16u) & 0xFFu);
    buf[offset + 3u] = static_cast<std::uint8_t>((v >> 24u) & 0xFFu);
}

std::vector<std::uint8_t> build_wav_pcm16(
    std::uint32_t sample_rate,
    std::uint16_t channels,
    const std::vector<std::int16_t>& samples,
    bool include_odd_junk_chunk = false) {
    std::vector<std::uint8_t> out;
    append_tag(out, "RIFF");
    append_le32(out, 0u); // patched below
    append_tag(out, "WAVE");

    if (include_odd_junk_chunk) {
        append_tag(out, "JUNK");
        append_le32(out, 3u);
        out.push_back(0xAAu);
        out.push_back(0xBBu);
        out.push_back(0xCCu);
        out.push_back(0x00u); // RIFF even-byte pad
    }

    const std::uint16_t block_align = static_cast<std::uint16_t>(channels * 2u);
    const std::uint32_t byte_rate = sample_rate * static_cast<std::uint32_t>(block_align);

    append_tag(out, "fmt ");
    append_le32(out, 16u);
    append_le16(out, 1u); // PCM
    append_le16(out, channels);
    append_le32(out, sample_rate);
    append_le32(out, byte_rate);
    append_le16(out, block_align);
    append_le16(out, 16u);

    const std::uint32_t data_bytes = static_cast<std::uint32_t>(samples.size() * 2u);
    append_tag(out, "data");
    append_le32(out, data_bytes);
    for (std::int16_t s : samples) {
        std::uint16_t raw = 0u;
        std::memcpy(&raw, &s, sizeof(raw));
        append_le16(out, raw);
    }

    write_le32_at(out, 4u, static_cast<std::uint32_t>(out.size() - 8u));
    return out;
}

std::vector<std::uint8_t> build_wav_pcm8(
    std::uint32_t sample_rate,
    std::uint16_t channels,
    const std::vector<std::uint8_t>& samples) {
    std::vector<std::uint8_t> out;
    append_tag(out, "RIFF");
    append_le32(out, 0u);
    append_tag(out, "WAVE");

    const std::uint16_t block_align = channels;
    const std::uint32_t byte_rate = sample_rate * static_cast<std::uint32_t>(block_align);

    append_tag(out, "fmt ");
    append_le32(out, 16u);
    append_le16(out, 1u);
    append_le16(out, channels);
    append_le32(out, sample_rate);
    append_le32(out, byte_rate);
    append_le16(out, block_align);
    append_le16(out, 8u);

    append_tag(out, "data");
    append_le32(out, static_cast<std::uint32_t>(samples.size()));
    out.insert(out.end(), samples.begin(), samples.end());
    if ((samples.size() & 1u) != 0u) {
        out.push_back(0u);
    }
    write_le32_at(out, 4u, static_cast<std::uint32_t>(out.size() - 8u));
    return out;
}

std::vector<std::uint8_t> build_wav_float32(
    std::uint32_t sample_rate,
    std::uint16_t channels,
    const std::vector<float>& samples,
    bool extensible = false) {
    std::vector<std::uint8_t> out;
    append_tag(out, "RIFF");
    append_le32(out, 0u);
    append_tag(out, "WAVE");

    const std::uint16_t block_align = static_cast<std::uint16_t>(channels * 4u);
    const std::uint32_t byte_rate = sample_rate * static_cast<std::uint32_t>(block_align);

    append_tag(out, "fmt ");
    if (extensible) {
        append_le32(out, 40u);
        append_le16(out, 0xFFFEu);
        append_le16(out, channels);
        append_le32(out, sample_rate);
        append_le32(out, byte_rate);
        append_le16(out, block_align);
        append_le16(out, 32u);
        append_le16(out, 22u); // cbSize
        append_le16(out, 32u); // validBitsPerSample
        append_le32(out, channels == 2u ? 3u : 4u); // channelMask
        // KSDATAFORMAT_SUBTYPE_IEEE_FLOAT: 00000003-0000-0010-8000-00aa00389b71
        append_le16(out, 3u);
        append_le16(out, 0u);
        const std::array<std::uint8_t, 12> tail = {
            0x00u, 0x00u, 0x10u, 0x00u, 0x80u, 0x00u,
            0x00u, 0xAAu, 0x00u, 0x38u, 0x9Bu, 0x71u,
        };
        out.insert(out.end(), tail.begin(), tail.end());
    } else {
        append_le32(out, 16u);
        append_le16(out, 3u); // IEEE float
        append_le16(out, channels);
        append_le32(out, sample_rate);
        append_le32(out, byte_rate);
        append_le16(out, block_align);
        append_le16(out, 32u);
    }

    append_tag(out, "data");
    append_le32(out, static_cast<std::uint32_t>(samples.size() * 4u));
    for (float f : samples) {
        std::uint32_t raw = 0u;
        std::memcpy(&raw, &f, sizeof(raw));
        append_le32(out, raw);
    }

    write_le32_at(out, 4u, static_cast<std::uint32_t>(out.size() - 8u));
    return out;
}

double compute_rms(const std::vector<std::int16_t>& pcm, bool left_channel, bool right_channel) {
    if (pcm.empty()) {
        return 0.0;
    }
    double sum_sq = 0.0;
    std::size_t count = 0u;
    for (std::size_t i = 0u; i + 1u < pcm.size(); i += 2u) {
        if (left_channel) {
            const double v = static_cast<double>(pcm[i]) / 32768.0;
            sum_sq += v * v;
            ++count;
        }
        if (right_channel) {
            const double v = static_cast<double>(pcm[i + 1u]) / 32768.0;
            sum_sq += v * v;
            ++count;
        }
    }
    return count > 0u ? std::sqrt(sum_sq / static_cast<double>(count)) : 0.0;
}

bool all_zero(const std::vector<std::int16_t>& pcm) {
    return std::all_of(pcm.begin(), pcm.end(), [](std::int16_t s) { return s == 0; });
}

struct TempDirGuard {
    std::filesystem::path dir;
    explicit TempDirGuard(const std::string& prefix) {
        const auto stamp = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        dir = std::filesystem::temp_directory_path() / (prefix + "_" + std::to_string(stamp));
        std::filesystem::create_directories(dir);
    }
    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

void write_bytes_file(const std::filesystem::path& path, const std::vector<std::uint8_t>& data) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Failed to create test file: " + path.string());
    }
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!out) {
        throw std::runtime_error("Failed to write test file: " + path.string());
    }
}

void write_text_file(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Failed to create test text file: " + path.string());
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) {
        throw std::runtime_error("Failed to write test text file: " + path.string());
    }
}

// ============================================================================
// Test Group 1: Catalog & Cue Metadata
// ============================================================================
void test_catalog_and_cues() {
    const auto& cues = all_classic_audio_cues();
    CHECK(cues.size() == kClassicAudioCueCount);
    static_assert(kClassicBgmCueCount == 10u, "Expected 10 BGM cues");
    static_assert(kClassicSfxCueCount == 16u, "Expected 16 SFX cues");

    std::size_t bgm_count = 0u;
    std::size_t sfx_count = 0u;
    for (std::size_t i = 0u; i < cues.size(); ++i) {
        const ClassicAudioCue cue = cues[i];
        CHECK(static_cast<std::size_t>(cue) == i);
        const bool is_bgm = is_bgm_audio_cue(cue);
        const bool is_sfx = is_sfx_audio_cue(cue);
        CHECK(is_bgm != is_sfx);
        if (is_bgm) {
            ++bgm_count;
        } else {
            ++sfx_count;
        }
        const std::string_view id = classic_audio_cue_id(cue);
        CHECK(!id.empty());
        const auto parsed = parse_classic_audio_cue(id);
        CHECK(parsed.has_value());
        CHECK(*parsed == cue);
    }
    CHECK(bgm_count == kClassicBgmCueCount);
    CHECK(sfx_count == kClassicSfxCueCount);

    CHECK(!parse_classic_audio_cue("").has_value());
    CHECK(!parse_classic_audio_cue("TITLE_THEME").has_value());
    CHECK(!parse_classic_audio_cue("nonexistent_cue").has_value());

    const auto invalid_cue = static_cast<ClassicAudioCue>(200u);
    CHECK(!is_bgm_audio_cue(invalid_cue));
    CHECK(!is_sfx_audio_cue(invalid_cue));
    CHECK_THROWS(classic_audio_cue_id(invalid_cue));

    ClassicAudioMixer mixer;
    CHECK(!mixer.has_override(invalid_cue));
    CHECK_THROWS(mixer.track_info(invalid_cue));
}

// ============================================================================
// Test Group 2: Config Validation, Move Semantics, & Atomic Setters
// ============================================================================
void test_config_and_atomic_setters() {
    ClassicAudioMixer default_mixer;
    CHECK(default_mixer.sample_rate() == 44100u);
    CHECK(default_mixer.master_volume() == 1.0f);
    CHECK(default_mixer.bgm_volume() == 1.0f);
    CHECK(default_mixer.sfx_volume() == 1.0f);
    CHECK(!default_mixer.is_muted());
    CHECK(!default_mixer.is_headless_silent());
    CHECK(default_mixer.config().max_sfx_polyphony == 16u);
    CHECK(!default_mixer.current_bgm().has_value());
    CHECK(!default_mixer.is_bgm_crossfading());
    CHECK(default_mixer.bgm_position_samples() == 0u);
    CHECK(default_mixer.bgm_loop_count() == 0u);
    CHECK(default_mixer.active_sfx_count() == 0u);

    // 48000 Hz + move construction/assignment
    ClassicAudioConfig cfg48{};
    cfg48.sample_rate = 48000u;
    cfg48.master_volume = 0.8f;
    cfg48.bgm_volume = 0.6f;
    cfg48.sfx_volume = 0.7f;
    cfg48.max_sfx_polyphony = 8u;
    ClassicAudioMixer moved_from(cfg48);
    ClassicAudioMixer moved_to(std::move(moved_from));
    CHECK(moved_to.sample_rate() == 48000u);
    CHECK(moved_to.master_volume() == 0.8f);
    CHECK(moved_to.config().max_sfx_polyphony == 8u);

    ClassicAudioMixer assigned;
    assigned = std::move(moved_to);
    CHECK(assigned.sample_rate() == 48000u);

    // Invalid configs
    const float nan_f = std::numeric_limits<float>::quiet_NaN();
    const float inf_f = std::numeric_limits<float>::infinity();

    for (std::uint32_t bad_sr : {0u, 22050u, 96000u}) {
        ClassicAudioConfig bad{};
        bad.sample_rate = bad_sr;
        CHECK_THROWS(ClassicAudioMixer(bad));
    }
    for (float bad_vol : {-0.01f, 1.01f, nan_f, inf_f, -inf_f}) {
        ClassicAudioConfig b1{};
        b1.master_volume = bad_vol;
        CHECK_THROWS(ClassicAudioMixer(b1));
        ClassicAudioConfig b2{};
        b2.bgm_volume = bad_vol;
        CHECK_THROWS(ClassicAudioMixer(b2));
        ClassicAudioConfig b3{};
        b3.sfx_volume = bad_vol;
        CHECK_THROWS(ClassicAudioMixer(b3));
    }
    {
        ClassicAudioConfig bad{};
        bad.max_sfx_polyphony = 0u;
        CHECK_THROWS(ClassicAudioMixer(bad));
        bad.max_sfx_polyphony = 65u;
        CHECK_THROWS(ClassicAudioMixer(bad));
    }

    // Atomic volume setters preserve previous value on error
    default_mixer.set_master_volume(0.55f);
    default_mixer.set_bgm_volume(0.45f);
    default_mixer.set_sfx_volume(0.35f);
    CHECK_THROWS(default_mixer.set_master_volume(-0.1f));
    CHECK_THROWS(default_mixer.set_master_volume(nan_f));
    CHECK(default_mixer.master_volume() == 0.55f);
    CHECK_THROWS(default_mixer.set_bgm_volume(1.5f));
    CHECK_THROWS(default_mixer.set_bgm_volume(inf_f));
    CHECK(default_mixer.bgm_volume() == 0.45f);
    CHECK_THROWS(default_mixer.set_sfx_volume(-inf_f));
    CHECK_THROWS(default_mixer.set_sfx_volume(1.001f));
    CHECK(default_mixer.sfx_volume() == 0.35f);

    // render_frames edge cases
    default_mixer.render_frames(nullptr, 0u); // valid no-op
    CHECK(default_mixer.render_frames(0u).empty());
    CHECK_THROWS(default_mixer.render_frames(nullptr, 4u));
}

// ============================================================================
// Test Group 3: Built-in 5-Channel NES APU Synth Coverage & Determinism
// ============================================================================
void test_builtin_synth_and_determinism() {
    ClassicAudioMixer mixer;

    // Verify all 10 BGM tracks render non-zero audio and valid track_info
    for (const ClassicAudioCue cue : all_classic_audio_cues()) {
        const ClassicAudioTrackInfo info = mixer.track_info(cue);
        CHECK(info.cue == cue);
        CHECK(info.source == ClassicAudioSourceKind::builtin_apu_synth);
        CHECK(info.sample_rate == 44100u);
        CHECK(info.total_samples > 0u);
        CHECK(info.loop_end_sample == info.total_samples);
        CHECK(info.gain_db == 0.0f);

        if (is_bgm_audio_cue(cue)) {
            CHECK(info.loop_start_sample < info.total_samples);
            mixer.reset();
            mixer.play_bgm(cue, 0u);
            CHECK(mixer.current_bgm() == cue);
            const auto pcm = mixer.render_frames(4096u);
            CHECK(pcm.size() == 8192u);
            CHECK(compute_rms(pcm, true, true) > 0.01);
        } else {
            CHECK(info.loop_start_sample == 0u);
            mixer.reset();
            mixer.play_sfx(cue);
            CHECK(mixer.active_sfx_count() == 1u);
            const auto pcm = mixer.render_frames(static_cast<std::size_t>(info.total_samples) + 16u);
            CHECK(compute_rms(pcm, true, true) > 0.002);
            CHECK(mixer.active_sfx_count() == 0u);
        }
    }

    // Strict bit-for-bit determinism at 44100 Hz and 48000 Hz
    for (std::uint32_t sr : {44100u, 48000u}) {
        ClassicAudioConfig cfg{};
        cfg.sample_rate = sr;
        ClassicAudioMixer a(cfg);
        ClassicAudioMixer b(cfg);

        a.play_bgm(ClassicAudioCue::home_possession_bgm, 0u);
        b.play_bgm(ClassicAudioCue::home_possession_bgm, 0u);
        a.play_sfx(ClassicAudioCue::ball_kick_shot, -0.35f, 1.2f);
        b.play_sfx(ClassicAudioCue::ball_kick_shot, -0.35f, 1.2f);

        const auto p1a = a.render_frames(2048u);
        const auto p1b = b.render_frames(2048u);
        CHECK(p1a == p1b);

        a.play_bgm(ClassicAudioCue::special_duel_bgm, 40u);
        b.play_bgm(ClassicAudioCue::special_duel_bgm, 40u);
        a.play_sfx(ClassicAudioCue::special_shot_roar, 0.5f, 1.0f);
        b.play_sfx(ClassicAudioCue::special_shot_roar, 0.5f, 1.0f);

        const auto p2a = a.render_frames(4096u);
        const auto p2b = b.render_frames(4096u);
        CHECK(p2a == p2b);
    }

    // BGM intro + loop-point wrap verification
    mixer.reset();
    const ClassicAudioTrackInfo title_info = mixer.track_info(ClassicAudioCue::title_theme);
    mixer.play_bgm(ClassicAudioCue::title_theme, 0u);
    CHECK(mixer.bgm_loop_count() == 0u);

    // Calling play_bgm with the same active track is a no-op
    (void)mixer.render_frames(512u);
    CHECK(mixer.bgm_position_samples() == 512u);
    mixer.play_bgm(ClassicAudioCue::title_theme, 50u);
    CHECK(mixer.bgm_position_samples() == 512u);
    CHECK(!mixer.is_bgm_crossfading());

    // Advance past total_samples in chunks to verify loop wrap & counter
    std::uint64_t remaining = title_info.total_samples - 512u + 100u;
    while (remaining > 0u) {
        const std::size_t chunk = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, 8192u));
        (void)mixer.render_frames(chunk);
        remaining -= chunk;
    }
    CHECK(mixer.bgm_loop_count() >= 1u);
    CHECK(mixer.bgm_position_samples() >= title_info.loop_start_sample);
    CHECK(mixer.bgm_position_samples() < title_info.loop_end_sample);

    // Type-checked cue dispatch
    CHECK_THROWS(mixer.play_bgm(ClassicAudioCue::menu_cursor));
    CHECK_THROWS(mixer.play_sfx(ClassicAudioCue::title_theme));
}

// ============================================================================
// Test Group 4: Crossfade, Fade-Out, Independent Gains, Mute, & Headless
// ============================================================================
void test_mixing_controls_and_fades() {
    ClassicAudioMixer mixer;

    // Crossfade transition
    mixer.play_bgm(ClassicAudioCue::home_possession_bgm, 0u);
    (void)mixer.render_frames(512u);
    mixer.play_bgm(ClassicAudioCue::away_possession_bgm, 50u);
    CHECK(mixer.current_bgm() == ClassicAudioCue::away_possession_bgm);
    CHECK(mixer.is_bgm_crossfading());

    // 50 ms at 44100 Hz = 2205 samples; after 1000 samples still crossfading
    const auto mid_xfade = mixer.render_frames(1000u);
    CHECK(mixer.is_bgm_crossfading());
    CHECK(compute_rms(mid_xfade, true, true) > 0.01);

    // After 1500 more samples crossfade must be complete
    (void)mixer.render_frames(1500u);
    CHECK(!mixer.is_bgm_crossfading());
    CHECK(mixer.current_bgm() == ClassicAudioCue::away_possession_bgm);

    // Smooth fade-out
    mixer.stop_bgm(25u); // ~1103 samples
    CHECK(!mixer.current_bgm().has_value());
    CHECK(mixer.is_bgm_crossfading());
    const auto fade_first = mixer.render_frames(500u);
    CHECK(mixer.is_bgm_crossfading());
    CHECK(compute_rms(fade_first, true, true) > 0.005);
    (void)mixer.render_frames(800u);
    CHECK(!mixer.is_bgm_crossfading());
    const auto after_fade = mixer.render_frames(256u);
    CHECK(all_zero(after_fade));

    // Immediate stop_bgm(0)
    mixer.play_bgm(ClassicAudioCue::victory_result_bgm, 0u);
    mixer.stop_bgm(0u);
    CHECK(!mixer.current_bgm().has_value());
    CHECK(!mixer.is_bgm_crossfading());
    CHECK(all_zero(mixer.render_frames(128u)));

    // Independent BGM vs SFX gain isolation
    mixer.reset();
    mixer.play_bgm(ClassicAudioCue::special_duel_bgm, 0u);
    mixer.set_bgm_volume(0.0f);
    mixer.set_sfx_volume(1.0f);
    CHECK(all_zero(mixer.render_frames(512u))); // BGM silenced
    mixer.play_sfx(ClassicAudioCue::referee_whistle_short);
    CHECK(compute_rms(mixer.render_frames(512u), true, true) > 0.01); // SFX audible

    mixer.reset();
    mixer.set_bgm_volume(1.0f);
    mixer.set_sfx_volume(0.0f);
    mixer.play_sfx(ClassicAudioCue::ball_kick_shot);
    CHECK(all_zero(mixer.render_frames(512u))); // SFX silenced
    mixer.play_bgm(ClassicAudioCue::title_theme, 0u);
    const auto full_bgm = mixer.render_frames(2048u);
    const double rms_full = compute_rms(full_bgm, true, true);
    CHECK(rms_full > 0.01);

    // Master volume scaling
    ClassicAudioMixer half_mixer;
    half_mixer.set_master_volume(0.5f);
    half_mixer.play_bgm(ClassicAudioCue::title_theme, 0u);
    const auto half_bgm = half_mixer.render_frames(2048u);
    const double rms_half = compute_rms(half_bgm, true, true);
    CHECK(rms_half > 0.005);
    CHECK(std::abs((rms_half / rms_full) - 0.5) < 0.02);

    // Mute & headless_silent output exact zeros while still advancing playback timelines
    mixer.reset();
    mixer.set_bgm_volume(1.0f);
    mixer.set_sfx_volume(1.0f);
    mixer.set_muted(true);
    mixer.play_bgm(ClassicAudioCue::pre_match_briefing, 0u);
    mixer.play_sfx(ClassicAudioCue::menu_cursor);
    const auto muted_pcm = mixer.render_frames(2048u);
    CHECK(all_zero(muted_pcm));
    CHECK(mixer.bgm_position_samples() == 2048u);

    mixer.set_muted(false);
    mixer.set_headless_silent(true);
    CHECK(mixer.is_headless_silent());
    const auto headless_pcm = mixer.render_frames(2048u);
    CHECK(all_zero(headless_pcm));
    CHECK(mixer.bgm_position_samples() == 4096u);

    // Reset clears voices but preserves config
    mixer.set_headless_silent(false);
    mixer.set_master_volume(0.75f);
    mixer.play_sfx(ClassicAudioCue::crowd_goal_cheer);
    CHECK(mixer.active_sfx_count() == 1u);
    mixer.reset();
    CHECK(!mixer.current_bgm().has_value());
    CHECK(mixer.active_sfx_count() == 0u);
    CHECK(mixer.master_volume() == 0.75f);
}

// ============================================================================
// Test Group 5: Polyphonic SFX, Voice Stealing, Panning, & Validation
// ============================================================================
void test_polyphonic_sfx_and_panning() {
    ClassicAudioConfig cfg{};
    cfg.max_sfx_polyphony = 4u;
    ClassicAudioMixer mixer(cfg);

    // Fill all 4 voices then trigger 2 more (oldest voice stolen, count stays capped at 4)
    mixer.play_sfx(ClassicAudioCue::crowd_goal_cheer);
    mixer.play_sfx(ClassicAudioCue::referee_whistle_long);
    mixer.play_sfx(ClassicAudioCue::special_shot_roar);
    mixer.play_sfx(ClassicAudioCue::player_blow_away);
    CHECK(mixer.active_sfx_count() == 4u);

    mixer.play_sfx(ClassicAudioCue::keeper_catch);
    mixer.play_sfx(ClassicAudioCue::goal_post_clang);
    CHECK(mixer.active_sfx_count() == 4u);

    // Invalid pan or gain_scale must throw without altering active voices
    const float nan_f = std::numeric_limits<float>::quiet_NaN();
    CHECK_THROWS(mixer.play_sfx(ClassicAudioCue::menu_cursor, -1.01f, 1.0f));
    CHECK_THROWS(mixer.play_sfx(ClassicAudioCue::menu_cursor, 1.01f, 1.0f));
    CHECK_THROWS(mixer.play_sfx(ClassicAudioCue::menu_cursor, nan_f, 1.0f));
    CHECK_THROWS(mixer.play_sfx(ClassicAudioCue::menu_cursor, 0.0f, -0.01f));
    CHECK_THROWS(mixer.play_sfx(ClassicAudioCue::menu_cursor, 0.0f, 2.01f));
    CHECK_THROWS(mixer.play_sfx(ClassicAudioCue::menu_cursor, 0.0f, nan_f));
    CHECK(mixer.active_sfx_count() == 4u);

    mixer.stop_all_sfx();
    CHECK(mixer.active_sfx_count() == 0u);
    CHECK(all_zero(mixer.render_frames(128u)));

    // Stereo panning verification: left vs right
    mixer.play_sfx(ClassicAudioCue::referee_whistle_short, -1.0f, 1.0f);
    const auto pan_left = mixer.render_frames(2048u);
    const double left_l = compute_rms(pan_left, true, false);
    const double left_r = compute_rms(pan_left, false, true);
    CHECK(left_l > 0.01);
    CHECK(left_r < left_l * 0.05);

    mixer.stop_all_sfx();
    mixer.play_sfx(ClassicAudioCue::referee_whistle_short, 1.0f, 1.0f);
    const auto pan_right = mixer.render_frames(2048u);
    const double right_l = compute_rms(pan_right, true, false);
    const double right_r = compute_rms(pan_right, false, true);
    CHECK(right_r > 0.01);
    CHECK(right_l < right_r * 0.05);
}

// ============================================================================
// Test Group 6: RIFF WAV Decoder (PCM8, PCM16, Float32, Extensible, Malformed)
// ============================================================================
void test_wav_decoder() {
    // PCM8 mono
    {
        const auto bytes = build_wav_pcm8(44100u, 1u, {0u, 128u, 255u});
        const DecodedWavAudio wav = decode_wav_bytes(bytes);
        CHECK(wav.sample_rate == 44100u);
        CHECK(wav.source_channels == 1u);
        CHECK(wav.source_bits_per_sample == 8u);
        CHECK(wav.frame_count == 3u);
        CHECK(wav.stereo_frames.size() == 6u);
        CHECK(std::abs(wav.stereo_frames[0] - (-1.0f)) < 1e-5f);
        CHECK(std::abs(wav.stereo_frames[1] - (-1.0f)) < 1e-5f);
        CHECK(std::abs(wav.stereo_frames[2] - 0.0f) < 1e-5f);
        CHECK(std::abs(wav.stereo_frames[4] - (127.0f / 128.0f)) < 1e-5f);
    }

    // PCM16 stereo with odd-sized JUNK chunk before fmt
    {
        const auto bytes = build_wav_pcm16(48000u, 2u, {-32768, 16384, 0, -16384}, true);
        const DecodedWavAudio wav = decode_wav_bytes(bytes);
        CHECK(wav.sample_rate == 48000u);
        CHECK(wav.source_channels == 2u);
        CHECK(wav.source_bits_per_sample == 16u);
        CHECK(wav.frame_count == 2u);
        CHECK(std::abs(wav.stereo_frames[0] - (-1.0f)) < 1e-5f);
        CHECK(std::abs(wav.stereo_frames[1] - 0.5f) < 1e-5f);
        CHECK(std::abs(wav.stereo_frames[2] - 0.0f) < 1e-5f);
        CHECK(std::abs(wav.stereo_frames[3] - (-0.5f)) < 1e-5f);
    }

    // IEEE Float32 stereo (standard + WAVE_FORMAT_EXTENSIBLE)
    for (bool extensible : {false, true}) {
        const auto bytes = build_wav_float32(44100u, 2u, {0.25f, -0.75f, 1.0f, -1.0f}, extensible);
        const DecodedWavAudio wav = decode_wav_bytes(bytes);
        CHECK(wav.sample_rate == 44100u);
        CHECK(wav.source_channels == 2u);
        CHECK(wav.source_bits_per_sample == 32u);
        CHECK(wav.frame_count == 2u);
        CHECK(std::abs(wav.stereo_frames[0] - 0.25f) < 1e-6f);
        CHECK(std::abs(wav.stereo_frames[1] - (-0.75f)) < 1e-6f);
    }

    // Malformed WAV rejections
    CHECK_THROWS(decode_wav_bytes({}));
    CHECK_THROWS(decode_wav_bytes({'R', 'I', 'F', 'F', 4u, 0u, 0u, 0u, 'A', 'V', 'I', ' '}));

    // Truncated payload
    {
        auto truncated = build_wav_pcm16(44100u, 1u, {1000, 2000, 3000});
        truncated.pop_back();
        CHECK_THROWS(decode_wav_bytes(truncated));
    }

    // NaN sample in Float32 WAV
    {
        const auto nan_wav = build_wav_float32(44100u, 1u, {0.5f, std::numeric_limits<float>::quiet_NaN()});
        CHECK_THROWS(decode_wav_bytes(nan_wav));
    }

    // Inf sample in Float32 WAV
    {
        const auto inf_wav = build_wav_float32(44100u, 1u, {std::numeric_limits<float>::infinity()});
        CHECK_THROWS(decode_wav_bytes(inf_wav));
    }

    // Unsupported channel count (3)
    {
        auto bad_ch = build_wav_pcm16(44100u, 1u, {100, 200, 300});
        // channels field is at offset 22 (12 RIFF + 8 fmt header + 2 audio_format)
        bad_ch[22] = 3u;
        bad_ch[23] = 0u;
        CHECK_THROWS(decode_wav_bytes(bad_ch));
    }

    // Unsupported sample rate (4000 Hz)
    {
        const auto bad_sr = build_wav_pcm16(4000u, 1u, {100, 200});
        CHECK_THROWS(decode_wav_bytes(bad_sr));
    }

    // Empty data chunk
    {
        const auto empty_data = build_wav_pcm16(44100u, 1u, {});
        CHECK_THROWS(decode_wav_bytes(empty_data));
    }

    // Missing file
    CHECK_THROWS(decode_wav_file(std::filesystem::path("nonexistent_audio_mixer_test_file.wav")));
}

// ============================================================================
// Test Group 7: JSON Manifest Parser & Path-Traversal Security Guard
// ============================================================================
void test_manifest_parser_and_path_security() {
    const std::string valid_json = R"({
        "format_version": 1,
        "pack_name": "Classic \u0041udio Pack",
        "author": "Tester",
        "description": "Unit test pack",
        "track_overrides": {
            "title_theme": {
                "path": "bgm/title.wav",
                "loop_start_sample": 100,
                "loop_end_sample": 2000,
                "gain_db": -3.5
            },
            "ball_kick_shot": {
                "path": "sfx/shot.wav",
                "gain_db": 6
            }
        }
    })";
    const ClassicAudioPackManifest manifest = parse_audio_pack_manifest_json(valid_json);
    CHECK(manifest.format_version == 1u);
    CHECK(manifest.pack_name == "Classic Audio Pack");
    CHECK(manifest.track_overrides.size() == 2u);

    // Malformed / invalid manifests
    CHECK_THROWS(parse_audio_pack_manifest_json("{"));
    CHECK_THROWS(parse_audio_pack_manifest_json("[]"));
    CHECK_THROWS(parse_audio_pack_manifest_json(R"({"track_overrides":{}} trailing)"));
    CHECK_THROWS(parse_audio_pack_manifest_json(R"({"format_version":2,"track_overrides":{}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(R"({"pack_name":"no_overrides"})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(R"({"unknown_key":1,"track_overrides":{}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"unknown_cue":{"path":"a.wav"}}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"title_theme":{"path":"a.wav","bogus":1}}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"title_theme":{"path":""}}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"title_theme":{"path":"a.wav","loop_end_sample":0}}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"title_theme":{"path":"a.wav","loop_start_sample":500,"loop_end_sample":500}}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"title_theme":{"path":"a.wav","loop_start_sample":-1}}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"title_theme":{"path":"a.wav","loop_start_sample":1.5}}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"title_theme":{"path":"a.wav","gain_db":-61.0}}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"title_theme":{"path":"a.wav","gain_db":25.0}}})"));
    CHECK_THROWS(parse_audio_pack_manifest_json(
        R"({"track_overrides":{"title_theme":{"path":"a.wav"},"title_theme":{"path":"b.wav"}}})"));

    // Path-traversal security guard
    TempDirGuard tmp("cmj_audio_path_guard");
    const auto safe = resolve_safe_pack_relative_path(tmp.dir, "bgm/title.wav");
    CHECK(safe.filename() == "title.wav");

    const std::array<std::string_view, 14> unsafe_paths = {
        "",
        "/etc/passwd",
        "\\windows\\system.ini",
        "C:evil.wav",
        "C:\\evil.wav",
        "bgm/file:stream.wav",
        "../outside.wav",
        "bgm/../outside.wav",
        "./title.wav",
        "bgm//title.wav",
        "bgm/",
        "bgm /title.wav",
        "bgm./title.wav",
        "bgm/bad\nname.wav",
    };
    for (std::string_view bad : unsafe_paths) {
        CHECK_THROWS(resolve_safe_pack_relative_path(tmp.dir, bad));
    }
}

// ============================================================================
// Test Group 8: External Audio Pack Overrides & Atomic Failure Handling
// ============================================================================
void test_external_audio_pack_and_atomicity() {
    TempDirGuard tmp("cmj_audio_pack_test");
    const auto pack_a = tmp.dir / "pack_a";
    const auto pack_b = tmp.dir / "pack_b_fallback";
    const auto pack_bad = tmp.dir / "pack_bad";

    // Generate deterministic 44100 Hz stereo sine BGM (400 frames)
    std::vector<std::int16_t> bgm_samples(400u * 2u, 0);
    for (std::size_t i = 0u; i < 400u; ++i) {
        const double t = static_cast<double>(i) / 44100.0;
        const auto s = static_cast<std::int16_t>(std::lround(std::sin(2.0 * 3.14159265358979323846 * 440.0 * t) * 16000.0));
        bgm_samples[i * 2u] = s;
        bgm_samples[i * 2u + 1u] = s;
    }
    write_bytes_file(pack_a / "bgm" / "title.wav", build_wav_pcm16(44100u, 2u, bgm_samples));

    // Generate deterministic 48000 Hz mono float32 SFX (300 frames) to exercise resampler
    std::vector<float> sfx_samples(300u, 0.0f);
    for (std::size_t i = 0u; i < 300u; ++i) {
        const double t = static_cast<double>(i) / 48000.0;
        sfx_samples[i] = static_cast<float>(0.6 * std::sin(2.0 * 3.14159265358979323846 * 880.0 * t));
    }
    write_bytes_file(pack_a / "sfx" / "kick.wav", build_wav_float32(48000u, 1u, sfx_samples));

    const std::string manifest_a = R"({
        "format_version": 1,
        "pack_name": "Pack Alpha",
        "track_overrides": {
            "title_theme": {
                "path": "bgm/title.wav",
                "loop_start_sample": 100,
                "loop_end_sample": 300,
                "gain_db": -2.0
            },
            "ball_kick_shot": {
                "path": "sfx/kick.wav",
                "gain_db": 0.0
            }
        }
    })";
    write_text_file(pack_a / "audio_pack.json", manifest_a);

    ClassicAudioMixer mixer;
    mixer.play_bgm(ClassicAudioCue::title_theme, 0u);
    CHECK(!mixer.has_override(ClassicAudioCue::title_theme));

    // Load via directory (audio_pack.json) while title_theme is playing -> hot-rebinds BGM
    mixer.load_audio_pack_from_directory(pack_a);
    CHECK(mixer.has_override(ClassicAudioCue::title_theme));
    CHECK(mixer.has_override(ClassicAudioCue::ball_kick_shot));
    CHECK(!mixer.has_override(ClassicAudioCue::menu_cursor));

    const auto info = mixer.loaded_pack_info();
    CHECK(info.has_value());
    CHECK(info->pack_name == "Pack Alpha");
    CHECK(info->overridden_cues.size() == 2u);

    const ClassicAudioTrackInfo ti_bgm = mixer.track_info(ClassicAudioCue::title_theme);
    CHECK(ti_bgm.source == ClassicAudioSourceKind::external_wav);
    CHECK(ti_bgm.sample_rate == 44100u);
    CHECK(ti_bgm.total_samples == 400u);
    CHECK(ti_bgm.loop_start_sample == 100u);
    CHECK(ti_bgm.loop_end_sample == 300u);
    CHECK(std::abs(ti_bgm.gain_db - (-2.0f)) < 1e-5f);

    const ClassicAudioTrackInfo ti_sfx = mixer.track_info(ClassicAudioCue::ball_kick_shot);
    CHECK(ti_sfx.source == ClassicAudioSourceKind::external_wav);
    CHECK(ti_sfx.sample_rate == 48000u);
    CHECK(ti_sfx.total_samples == 300u);

    // Render overridden BGM past loop_end_sample (300) and verify custom loop wrap [100, 300)
    const auto bgm_pcm = mixer.render_frames(350u);
    CHECK(compute_rms(bgm_pcm, true, true) > 0.05);
    CHECK(mixer.bgm_loop_count() == 1u);
    CHECK(mixer.bgm_position_samples() == 150u);

    // Trigger resampled overridden SFX and verify completion
    mixer.stop_bgm(0u);
    mixer.play_sfx(ClassicAudioCue::ball_kick_shot);
    CHECK(mixer.active_sfx_count() == 1u);
    const auto sfx_pcm = mixer.render_frames(400u);
    CHECK(compute_rms(sfx_pcm, true, true) > 0.05);
    CHECK(mixer.active_sfx_count() == 0u);

    // Atomicity: failing pack loads MUST leave Pack Alpha completely intact
    // 1. Missing WAV file
    write_text_file(pack_bad / "missing_wav.json", R"({
        "format_version": 1,
        "pack_name": "Broken Missing WAV",
        "track_overrides": {
            "title_theme": { "path": "bgm/does_not_exist.wav" }
        }
    })");
    CHECK_THROWS(mixer.load_audio_pack(pack_bad / "missing_wav.json"));

    // 2. Out-of-bounds loop_end_sample against actual WAV length
    write_bytes_file(pack_bad / "short.wav", build_wav_pcm16(44100u, 1u, {1000, 2000, 3000, 4000}));
    write_text_file(pack_bad / "oob_loop.json", R"({
        "format_version": 1,
        "pack_name": "Broken OOB Loop",
        "track_overrides": {
            "title_theme": { "path": "short.wav", "loop_start_sample": 1, "loop_end_sample": 100 }
        }
    })");
    CHECK_THROWS(mixer.load_audio_pack(pack_bad / "oob_loop.json"));

    // 3. Path traversal in manifest
    write_text_file(pack_bad / "traversal.json", R"({
        "format_version": 1,
        "pack_name": "Broken Traversal",
        "track_overrides": {
            "title_theme": { "path": "../pack_a/bgm/title.wav" }
        }
    })");
    CHECK_THROWS(mixer.load_audio_pack(pack_bad / "traversal.json"));

    // 4. Empty directory without manifest
    CHECK_THROWS(mixer.load_audio_pack_from_directory(pack_bad));

    // Confirm Pack Alpha is still active and untouched
    CHECK(mixer.loaded_pack_info().has_value());
    CHECK(mixer.loaded_pack_info()->pack_name == "Pack Alpha");
    CHECK(mixer.has_override(ClassicAudioCue::title_theme));
    CHECK(mixer.has_override(ClassicAudioCue::ball_kick_shot));

    // Fallback manifest.json discovery
    write_bytes_file(pack_b / "whistle.wav", build_wav_pcm16(44100u, 1u, {5000, -5000, 5000, -5000}));
    write_text_file(pack_b / "manifest.json", R"({
        "format_version": 1,
        "pack_name": "Fallback Pack",
        "track_overrides": {
            "referee_whistle_short": { "path": "whistle.wav" }
        }
    })");
    mixer.load_audio_pack_from_directory(pack_b);
    CHECK(mixer.loaded_pack_info().has_value());
    CHECK(mixer.loaded_pack_info()->pack_name == "Fallback Pack");
    CHECK(!mixer.has_override(ClassicAudioCue::title_theme));
    CHECK(mixer.has_override(ClassicAudioCue::referee_whistle_short));

    // Starter-kit style audio_manifest.json discovery
    const auto pack_c = pack_b.parent_path() / "pack_c";
    std::filesystem::create_directories(pack_c);
    write_bytes_file(pack_c / "blip.wav", build_wav_pcm16(44100u, 1u, {3000, -3000, 3000, -3000}));
    write_text_file(pack_c / "audio_manifest.json", R"({
        "format_version": 1,
        "pack_name": "Starter Audio Manifest Pack",
        "track_overrides": {
            "text_typewriter_blip": { "path": "blip.wav" }
        }
    })");
    mixer.load_audio_pack_from_directory(pack_c);
    CHECK(mixer.loaded_pack_info().has_value());
    CHECK(mixer.loaded_pack_info()->pack_name == "Starter Audio Manifest Pack");
    CHECK(mixer.has_override(ClassicAudioCue::text_typewriter_blip));
    CHECK(!mixer.has_override(ClassicAudioCue::referee_whistle_short));

    // clear_audio_pack reverts active BGM and clears pack info
    mixer.play_bgm(ClassicAudioCue::title_theme, 0u);
    mixer.clear_audio_pack();
    CHECK(!mixer.loaded_pack_info().has_value());
    CHECK(!mixer.has_override(ClassicAudioCue::referee_whistle_short));
    CHECK(mixer.track_info(ClassicAudioCue::referee_whistle_short).source ==
          ClassicAudioSourceKind::builtin_apu_synth);
    CHECK(mixer.current_bgm() == ClassicAudioCue::title_theme);
}

// ============================================================================
// Test Group 9: 60.0988 Hz NMI Accumulator & Classic Audio Event Router
// ============================================================================
void test_nmi_accumulator_and_audio_router() {
    ClassicNmiFrameAccumulator nmi;
    const auto t0 = ClassicNmiFrameAccumulator::Clock::time_point{};
    nmi.reset(t0);

    // 1 video frame (~16.64 ms) yields 1 NMI frame, 0 logic steps (1:3 divider).
    const auto f1 = nmi.advance(t0 + ClassicNmiFrameAccumulator::frame_period);
    CHECK(f1.nmi_frames == 1u && f1.logic_steps == 0u);

    // Next 2 video frames yield 2 NMI frames and 1 logic step (~20.03 Hz cadence).
    const auto f3 = nmi.advance(t0 + ClassicNmiFrameAccumulator::frame_period * 3);
    CHECK(f3.nmi_frames == 2u && f3.logic_steps == 1u);

    // Stall clamp limits catch-up to at most 4 NMI frames after long stalls.
    const auto stall = nmi.advance(t0 + std::chrono::seconds(5));
    CHECK(stall.nmi_frames == 4u && stall.logic_steps == 1u);

    ClassicAudioMixer mixer;
    ClassicAudioEventRouter router;
    MatchRuntimeState state{};
    state.last_sequence = 1u;
    state.session.phase = FieldSessionPhase::human_action_menu;
    state.session.current.field.side = 0u;
    router.observe(state, std::nullopt, mixer);
    CHECK(mixer.current_bgm() == ClassicAudioCue::home_possession_bgm);

    state.last_sequence = 2u;
    state.session.phase = FieldSessionPhase::goal_celebration_pending;
    router.observe(state, std::nullopt, mixer);
    CHECK(mixer.active_sfx_count() >= 1u);

    state.last_sequence = 3u;
    state.session.phase = FieldSessionPhase::match_result_pending;
    state.session.score = MatchScoreContext{2u, 1u, 0u};
    router.observe(state, std::nullopt, mixer);
    CHECK(mixer.current_bgm() == ClassicAudioCue::victory_result_bgm);

    state.last_sequence = 4u;
    router.observe(state, PassOutcome{PassOutcomeKind::received, 10u, true}, mixer);
    CHECK(mixer.active_sfx_count() >= 2u);

    // UI menu SFX & shot flight / keeper outcome cues fire cleanly.
    ClassicAudioEventRouter::play_menu_cursor(mixer);
    ClassicAudioEventRouter::play_menu_confirm(mixer);
    ClassicAudioEventRouter::play_menu_cancel(mixer);
    state.last_sequence = 5u;
    state.session.shot_flight.emplace();
    router.observe(state, std::nullopt, mixer);
    state.last_sequence = 6u;
    state.session.phase = FieldSessionPhase::keeper_possession;
    router.observe(state, std::nullopt, mixer);
    CHECK(mixer.active_sfx_count() >= 3u);

    // Block 29: play_test_chime + live mixer volume/mute adjustment check.
    mixer.stop_all_sfx();
    mixer.stop_bgm();
    mixer.set_bgm_volume(0.5f);
    mixer.set_sfx_volume(0.75f);
    mixer.set_muted(false);
    ClassicAudioEventRouter::play_test_chime(mixer);
    CHECK(mixer.active_sfx_count() >= 2u);
    const auto chime_pcm = mixer.render_frames(512u);
    bool any_nonzero = false;
    for (std::int16_t s : chime_pcm) {
        if (s != 0) {
            any_nonzero = true;
            break;
        }
    }
    CHECK(any_nonzero);

    mixer.set_muted(true);
    ClassicAudioEventRouter::play_test_chime(mixer);
    const auto muted_pcm = mixer.render_frames(256u);
    for (std::int16_t s : muted_pcm) {
        CHECK(s == 0);
    }
}

// ============================================================================
// Test Group 10: Sprint 14 Wave D Audio/Reload Stress & Cue Parity
// ============================================================================
void test_sprint14_wave_d_audio_sprite_reload_stress_and_cue_parity() {
    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() / "cmj_sprint14_wave_d_audio_stress";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir, ec);

    write_bytes_file(tmp_dir / "confirm.wav", build_wav_pcm16(44100u, 1u, {6000, -6000, 6000, -6000}));
    write_bytes_file(tmp_dir / "cancel.wav", build_wav_pcm16(44100u, 1u, {4000, -4000, 4000, -4000}));
    write_bytes_file(tmp_dir / "shot.wav", build_wav_pcm16(44100u, 1u, {9000, -9000, 9000, -9000}));
    const std::string ok_manifest = R"({
        "format_version": 1,
        "pack_name": "WaveDStressAudio",
        "track_overrides": {
            "menu_confirm": { "path": "confirm.wav" },
            "menu_cancel": { "path": "cancel.wav" },
            "ball_kick_shot": { "path": "shot.wav" }
        }
    })";
    const std::filesystem::path ok_path = tmp_dir / "audio_pack.json";
    const std::filesystem::path bad_json_path = tmp_dir / "broken.json";
    const std::filesystem::path bad_trav_path = tmp_dir / "trav.json";
    const std::filesystem::path bad_ext_path = tmp_dir / "rom.json";
    write_text_file(ok_path, ok_manifest);
    write_text_file(bad_json_path, "{ invalid_json");
    write_text_file(bad_trav_path, R"({"format_version":1,"pack_name":"Bad","track_overrides":{"menu_confirm":{"path":"../evil.wav"}}})");
    write_text_file(bad_ext_path, R"({"format_version":1,"pack_name":"BadExt","track_overrides":{"menu_confirm":{"path":"bad.nes"}}})");

    ClassicAudioMixer mixer;
    ClassicHostAudioEngine host_audio;
    ClassicAudioEventRouter router;
    mixer.load_audio_pack(ok_path);
    mixer.play_bgm(ClassicAudioCue::home_possession_bgm, 0u);
    mixer.set_bgm_volume(0.65f);
    mixer.set_sfx_volume(0.85f);

    for (int iter = 0; iter < 18; ++iter) {
        if ((iter % 3) == 0) {
            mixer.load_audio_pack(ok_path);
            ClassicAudioEventRouter::play_menu_confirm(mixer, &host_audio);
        } else if ((iter % 3) == 1) {
            CHECK_THROWS(mixer.load_audio_pack(bad_json_path));
            ClassicAudioEventRouter::play_menu_cancel(mixer, &host_audio);
        } else {
            CHECK_THROWS(mixer.load_audio_pack(iter % 2 == 0 ? bad_trav_path : bad_ext_path));
            ClassicAudioEventRouter::play_menu_cancel(mixer, &host_audio);
        }
        CHECK(mixer.loaded_pack_info().has_value());
        CHECK(mixer.loaded_pack_info()->pack_name == "WaveDStressAudio");
        CHECK(mixer.has_override(ClassicAudioCue::menu_confirm));
        CHECK(mixer.has_override(ClassicAudioCue::ball_kick_shot));
        CHECK(mixer.current_bgm() == ClassicAudioCue::home_possession_bgm);

        std::vector<std::int16_t> pcm(512u, 0);
        host_audio.render_frames(mixer, pcm.data(), 256u);
        bool any_nonzero = false;
        for (const std::int16_t s : pcm) {
            if (s != 0) {
                any_nonzero = true;
                break;
            }
        }
        CHECK(any_nonzero);
    }

    // Verify all catalog cues render non-overflowing deterministic PCM via built-in synth
    mixer.clear_audio_pack();
    for (const ClassicAudioCue cue : all_classic_audio_cues()) {
        CHECK(!classic_audio_cue_id(cue).empty());
        if (is_bgm_audio_cue(cue)) {
            mixer.play_bgm(cue, 0u);
        } else {
            mixer.play_sfx(cue);
        }
        const auto pcm_a = mixer.render_frames(128u);
        CHECK(pcm_a.size() == 256u);
    }
    MatchRuntimeState state{};
    state.last_sequence = 10u;
    state.session.phase = FieldSessionPhase::human_action_menu;
    router.observe(state, std::nullopt, mixer);
    CHECK(mixer.current_bgm() == ClassicAudioCue::home_possession_bgm);

    std::filesystem::remove_all(tmp_dir, ec);
}

// ============================================================================
// Test Group 11: Sprint 15 Wave A Gameplay SFX Routing & Self-Check JSON
// ============================================================================
void test_sprint15_wave_a_gameplay_sfx_routing_and_self_check_json() {
    // 1. Self-check report & JSON on built-in synth (zero external pack, non-mutating)
    ClassicAudioMixer mixer;
    mixer.play_bgm(ClassicAudioCue::title_theme, 0u);
    const auto rep0 = run_classic_audio_pack_self_check(mixer, 512u);
    CHECK(rep0.total_cue_count == kClassicAudioCueCount);
    CHECK(rep0.bgm_cue_count == kClassicBgmCueCount);
    CHECK(rep0.sfx_cue_count == kClassicSfxCueCount);
    CHECK(rep0.custom_wav_cue_count == 0u);
    CHECK(rep0.synth_fallback_cue_count == kClassicAudioCueCount);
    CHECK(rep0.unresolved_cue_count == 0u);
    CHECK(rep0.sample_rate == 44100u);
    CHECK(rep0.peak_pcm_abs > 0u && rep0.peak_pcm_abs <= 32767u);
    CHECK(rep0.peak_limit_valid);
    CHECK(rep0.deterministic_pcm_match);
    CHECK(rep0.pack_name.empty());
    CHECK(mixer.current_bgm() == ClassicAudioCue::title_theme); // unchanged

    const std::string j0_a = format_classic_audio_pack_self_check_json(rep0);
    const std::string j0_b = format_classic_audio_pack_self_check_json(run_classic_audio_pack_self_check(mixer, 512u));
    CHECK(j0_a == j0_b);
    CHECK(j0_a.find("\"total_cue_count\":26") != std::string::npos);
    CHECK(j0_a.find("\"custom_wav_cue_count\":0") != std::string::npos);
    CHECK(j0_a.find("\"synth_fallback_cue_count\":26") != std::string::npos);
    CHECK(j0_a.find("\"unresolved_cue_count\":0") != std::string::npos);
    CHECK(j0_a.find("\"peak_limit_valid\":true") != std::string::npos);
    CHECK(j0_a.find("\"deterministic_pcm_match\":true") != std::string::npos);

    // 2. Custom WAV audio pack self-check & reload inventory check
    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() / "cmj_sprint15_wave_a_audio_sc";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir, ec);
    write_bytes_file(tmp_dir / "kick.wav", build_wav_pcm16(44100u, 1u, {28000, -28000, 28000, -28000}));
    write_bytes_file(tmp_dir / "punch.wav", build_wav_pcm16(44100u, 1u, {24000, -24000, 24000, -24000}));
    write_bytes_file(tmp_dir / "roar.wav", build_wav_pcm16(44100u, 1u, {26000, -26000, 26000, -26000}));
    write_text_file(tmp_dir / "audio_pack.json", R"({
        "format_version": 1,
        "pack_name": "WaveASelfCheckAudio",
        "track_overrides": {
            "ball_kick_shot": { "path": "kick.wav" },
            "keeper_punch": { "path": "punch.wav" },
            "special_shot_roar": { "path": "roar.wav" }
        }
    })");
    mixer.load_audio_pack(tmp_dir / "audio_pack.json");
    const auto rep1 = run_classic_audio_pack_self_check(mixer, 512u);
    CHECK(rep1.total_cue_count == kClassicAudioCueCount);
    CHECK(rep1.custom_wav_cue_count == 3u);
    CHECK(rep1.synth_fallback_cue_count == kClassicAudioCueCount - 3u);
    CHECK(rep1.unresolved_cue_count == 0u);
    CHECK(rep1.peak_limit_valid && rep1.deterministic_pcm_match);
    CHECK(rep1.pack_name == "WaveASelfCheckAudio");
    const std::string j1 = format_classic_audio_pack_self_check_json(rep1);
    CHECK(j1.find("\"custom_wav_cue_count\":3") != std::string::npos);
    CHECK(j1.find("\"synth_fallback_cue_count\":23") != std::string::npos);
    CHECK(j1.find("\"pack_name\":\"WaveASelfCheckAudio\"") != std::string::npos);

    // 3. Complete Classic gameplay SFX transition routing via ClassicHostAudioEngine
    ClassicHostAudioEngine host_audio;
    ClassicMatchFlowState flow{};
    flow.stage = ClassicMatchFlowStage::interval;
    MatchRuntimeState st{};
    st.last_sequence = 1u;

    auto assert_nonzero_bounded = [&](std::size_t frames = 512u) {
        const auto pcm = host_audio.render_frames(mixer, frames);
        CHECK(pcm.size() == frames * 2u);
        bool nonzero = false;
        for (const std::int16_t s : pcm) {
            CHECK(s >= -32767 && s <= 32767);
            if (s != 0) nonzero = true;
        }
        CHECK(nonzero);
    };

    // Baseline pre-kickoff
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);

    // Mute BGM so only SFX activity proves each gameplay cue fired non-zero PCM
    mixer.set_bgm_volume(0.0f);
    mixer.set_sfx_volume(1.0f);

    // Kickoff whistle (interval -> playing)
    st.last_sequence = 2u;
    flow.stage = ClassicMatchFlowStage::playing;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);

    // Duel / tackle clash
    st.last_sequence = 3u;
    st.session.phase = FieldSessionPhase::field_contact_prepared;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);

    // Special move charge & release (triggers special_shot_roar override + kick_thump)
    st.last_sequence = 4u;
    st.session.phase = FieldSessionPhase::ordinary_human_pass_target;
    st.session.special_move_context.emplace();
    st.session.special_move_context->menu.emplace();
    st.session.special_move_context->menu->stage = SpecialMoveMenuStage::choosing;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);
    st.last_sequence = 5u;
    st.session.special_move_context->menu->stage = SpecialMoveMenuStage::normalized;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);

    // Shot kick
    st.last_sequence = 6u;
    st.session.special_move_context.reset();
    st.session.shot_flight.emplace();
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);

    // Keeper save & punch (uses keeper_punch custom WAV override too!)
    st.last_sequence = 7u;
    st.session.shot_flight.reset();
    st.session.phase = FieldSessionPhase::keeper_possession;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);
    st.last_sequence = 8u;
    st.session.phase = FieldSessionPhase::keeper_punch_recovery;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);

    // Goal roar
    st.last_sequence = 9u;
    st.session.score = MatchScoreContext{1u, 0u, 0u};
    st.session.phase = FieldSessionPhase::goal_celebration_pending;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    CHECK(host_audio.is_bgm_duck_active());
    assert_nonzero_bounded(256u);

    // Halftime & fulltime whistle
    st.last_sequence = 10u;
    flow.stage = ClassicMatchFlowStage::interval;
    st.session.phase = FieldSessionPhase::observed_interval_stamina;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);
    st.last_sequence = 11u;
    flow.stage = ClassicMatchFlowStage::finished;
    st.session.phase = FieldSessionPhase::match_result_pending;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    assert_nonzero_bounded(256u);

    // Menu confirm & cancel parity
    ClassicAudioEventRouter::play_menu_confirm(mixer, &host_audio);
    ClassicAudioEventRouter::play_menu_cancel(mixer, &host_audio);
    assert_nonzero_bounded(256u);

    std::filesystem::remove_all(tmp_dir, ec);
}

// ============================================================================
// Test Group 12: Sprint 15 Wave B Ducking, PK/Set-Piece Fanfare & Mute Parity
// ============================================================================
void test_sprint15_wave_b_ducking_fanfare_pk_setpiece_mute_and_mod_self_check() {
    CHECK(captain::classic_chiptune_sfx_name(ClassicChiptuneSfx::trophy_fanfare) == "trophy_fanfare");

    ClassicAudioMixer mixer;
    ClassicHostAudioEngine host_audio;
    ClassicMatchFlowState flow{};
    flow.stage = ClassicMatchFlowStage::playing;
    MatchRuntimeState st{};
    st.last_sequence = 1u;
    st.session.phase = FieldSessionPhase::human_action_menu;
    st.session.score = MatchScoreContext{1u, 1u, 0u};

    // Initial baseline sync establishes steady BGM without lingering duck
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    CHECK(host_audio.current_bgm_duck_pct() == 100);

    // Corner / Free-Kick boundary restart triggers whistle_short + crisp BGM duck & smooth release
    st.last_sequence = 2u;
    st.session.boundary_restart = BoundaryRestartContext{};
    st.session.boundary_restart->caller = BoundaryRestartCaller::corner;
    st.session.phase = FieldSessionPhase::player21_corner_setup;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    CHECK(host_audio.is_bgm_duck_active());
    CHECK(host_audio.current_bgm_duck_pct() < 100);
    const auto corner_pcm = host_audio.render_frames(mixer, 1024u);
    bool corner_nz = false;
    for (const std::int16_t s : corner_pcm) {
        CHECK(s >= -32767 && s <= 32767);
        if (s != 0) corner_nz = true;
    }
    CHECK(corner_nz);

    // Render enough frames (~1.5s) for duck release to return smoothly to 100%
    (void)host_audio.render_frames(mixer, 44100u + 22050u);
    CHECK(!host_audio.is_bgm_duck_active());
    CHECK(host_audio.current_bgm_duck_pct() == 100);

    // Penalty Shootout sequence: order_entry -> kicker -> goal -> final_presentation trophy fanfare
    st.session.boundary_restart.reset();
    flow.stage = ClassicMatchFlowStage::penalties;
    st.last_sequence = 3u;
    st.session.phase = FieldSessionPhase::penalty_shootout_pending;
    st.session.original_penalty.emplace();
    st.session.original_penalty->stage = ClassicOriginalPenaltyStage::order_entry;
    st.session.original_penalty->goals610 = {0u, 0u};
    const auto pk_track = host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    CHECK(pk_track == ClassicChiptuneBgmTrack::et_pk);
    CHECK(host_audio.is_bgm_duck_active());

    st.last_sequence = 4u;
    st.session.original_penalty->stage = ClassicOriginalPenaltyStage::kicker_presentation;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    CHECK(host_audio.synth().active_sfx_count() > 0u);

    st.last_sequence = 5u;
    st.session.original_penalty->goals610 = {1u, 0u};
    st.session.original_penalty->stage = ClassicOriginalPenaltyStage::result_presentation;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    CHECK(host_audio.current_bgm_duck_pct() <= 68);

    st.last_sequence = 6u;
    st.session.original_penalty->stage = ClassicOriginalPenaltyStage::final_presentation;
    (void)host_audio.sync_match_audio(st, flow, false, std::nullopt, false, false, mixer);
    const auto fanfare_pcm = host_audio.render_frames(mixer, 1024u);
    bool fanfare_nz = false;
    for (const std::int16_t s : fanfare_pcm) {
        CHECK(s >= -32767 && s <= 32767);
        if (s != 0) fanfare_nz = true;
    }
    CHECK(fanfare_nz);

    // Mute toggle clears queued synth voices cleanly and prevents phantom SFX bleed while muted
    ClassicHostAudioEngine::toggle_mute_with_feedback(mixer, host_audio);
    CHECK(mixer.is_muted());
    CHECK(host_audio.synth().active_sfx_count() == 0u);
    host_audio.play_sfx(ClassicChiptuneSfx::trophy_fanfare, mixer);
    CHECK(host_audio.synth().active_sfx_count() == 0u);
    const auto muted_pcm = host_audio.render_frames(mixer, 256u);
    for (const std::int16_t s : muted_pcm) {
        CHECK(s == 0);
    }

    // Unmute restores feedback cursor blip + test chime + whistle helpers
    ClassicHostAudioEngine::toggle_mute_with_feedback(mixer, host_audio);
    CHECK(!mixer.is_muted());
    CHECK(host_audio.synth().active_sfx_count() > 0u);
    host_audio.play_test_chime_chiptune_fallback(mixer);
    ClassicAudioEventRouter::play_whistle_kickoff(mixer, &host_audio);
    ClassicAudioEventRouter::play_whistle_halftime(mixer, &host_audio);
    ClassicAudioEventRouter::play_test_chime(mixer, &host_audio);
    const auto unmuted_pcm = host_audio.render_frames(mixer, 256u);
    bool unmuted_nz = false;
    for (const std::int16_t s : unmuted_pcm) {
        CHECK(s >= -32767 && s <= 32767);
        if (s != 0) unmuted_nz = true;
    }
    CHECK(unmuted_nz);
}

// ============================================================================
// Test Group 13: Live ClassicChiptuneHostBridge default-on parity
// ============================================================================
void test_live_chiptune_bridge_default_on_parity() {
    auto mixer = std::make_unique<ClassicAudioMixer>();
    auto host_audio = std::make_unique<ClassicHostAudioEngine>();
    auto st = std::make_unique<MatchRuntimeState>();
    auto flow = std::make_unique<ClassicMatchFlowState>();
    flow->stage = ClassicMatchFlowStage::playing;
    st->last_sequence = 1u;
    st->session.phase = FieldSessionPhase::control_ready;
    st->session.current.clock.remaining = 180u;

    // --audio-pack-self-check pcm_digest is a mixer-only contract: unaffected by the bridge.
    const auto rep_before = run_classic_audio_pack_self_check(*mixer, 512u);
    CHECK(host_audio->live_chiptune_enabled());
    (void)host_audio->sync_match_audio(*st, *flow, false, std::nullopt, false, false, *mixer);
    CHECK(host_audio->live_chiptune_owns_bgm());
    CHECK(host_audio->synth().current_bgm_track() == ClassicChiptuneBgmTrack::play_first_half);
    std::vector<std::int16_t> pcm(2048u * 2u, 0);
    host_audio->render_frames(*mixer, pcm.data(), 2048u);
    CHECK(!all_zero(pcm));
    for (const std::int16_t s : pcm) {
        CHECK(s >= -32767 && s <= 32767);
    }
    const auto rep_after = run_classic_audio_pack_self_check(*mixer, 512u);
    CHECK(rep_before.pcm_digest == rep_after.pcm_digest);
    CHECK(format_classic_audio_pack_self_check_json(rep_before) ==
          format_classic_audio_pack_self_check_json(rep_after));

    // Router helpers keep working through the live engine (stinger layer forwarded).
    ClassicAudioEventRouter::play_duel_cutin_cue(
        ClassicAudioEventRouter::DuelBeatCueKind::goal_celebration, *mixer, false, 0.0f, host_audio.get());
    CHECK(host_audio->live_chiptune_status().stinger_active);
    CHECK(host_audio->live_chiptune_status().active_crowd == ClassicCrowdEnvelopeKind::goal_swell);
    CHECK(host_audio->live_chiptune_status().active_sfx_count == 0u);
    CHECK(host_audio->synth().active_sfx_count() >= 2u);

    // --no-audio: bridge never syncs, output is exact silence.
    auto silent_mixer = std::make_unique<ClassicAudioMixer>();
    silent_mixer->set_headless_silent(true);
    auto silent_audio = std::make_unique<ClassicHostAudioEngine>();
    (void)silent_audio->sync_match_audio(*st, *flow, false, std::nullopt, false, false, *silent_mixer);
    silent_audio->dispatch_live_cue(ClassicHostAudioEventKind::goal_scored, *silent_mixer);
    std::fill(pcm.begin(), pcm.end(), std::int16_t{7});
    silent_audio->render_frames(*silent_mixer, pcm.data(), 2048u);
    CHECK(all_zero(pcm));
    CHECK(silent_audio->live_chiptune_status().sync_tick_count == 0u);

    // Live chiptune self-check passes and is deterministic.
    const auto chip = run_classic_chiptune_self_check(512u);
    CHECK(chip.all_checks_passed);
    CHECK(format_classic_chiptune_self_check_json(chip).find(
              "\"schema\":\"captain.classic.chiptune_self_check.v1\"") != std::string::npos);
}

} // namespace

int main() {
    try {
        test_catalog_and_cues();
        test_config_and_atomic_setters();
        test_builtin_synth_and_determinism();
        test_mixing_controls_and_fades();
        test_polyphonic_sfx_and_panning();
        test_wav_decoder();
        test_manifest_parser_and_path_security();
        test_external_audio_pack_and_atomicity();
        test_nmi_accumulator_and_audio_router();
        test_sprint14_wave_d_audio_sprite_reload_stress_and_cue_parity();
        test_sprint15_wave_a_gameplay_sfx_routing_and_self_check_json();
        test_sprint15_wave_b_ducking_fanfare_pk_setpiece_mute_and_mod_self_check();
        test_live_chiptune_bridge_default_on_parity();
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }

    std::cout << "[PASS] classic_agy_audio_mixer_tests: 13 test groups, "
              << g_assertions << " assertions passed.\n";
    return 0;
}
