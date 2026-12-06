#pragma once

#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_match_flow.hpp"
#include "captain/match_runtime.hpp"
#include "captain/pass_outcome.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace captain {

// Fixed-step accumulator aligned to authentic NTSC NES 60.0988 Hz NMI cadence
// (16.639263 ms/frame), emitting one Classic simulation logic step per 3 video
// frames (~20.03 Hz) while keeping audio mixing and input polling smooth at 60 Hz.
class ClassicNmiFrameAccumulator {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr Clock::duration frame_period = std::chrono::nanoseconds(16639263);

    struct StepCounts {
        unsigned nmi_frames = 0;
        unsigned logic_steps = 0;
    };

    void reset(Clock::time_point now) noexcept {
        last_ = now;
        accum_ = Clock::duration::zero();
        nmi_phase_ = 0u;
    }

    StepCounts advance(Clock::time_point now) noexcept {
        if (now <= last_) {
            return {};
        }
        auto delta = now - last_;
        last_ = now;
        if (delta > frame_period * 4) {
            delta = frame_period * 4;
        }
        accum_ += delta;
        StepCounts out{};
        while (accum_ >= frame_period && out.nmi_frames < 4u) {
            accum_ -= frame_period;
            ++out.nmi_frames;
            ++nmi_phase_;
            if (nmi_phase_ >= 3u) {
                nmi_phase_ = 0u;
                ++out.logic_steps;
            }
        }
        return out;
    }

private:
    Clock::time_point last_{};
    Clock::duration accum_{};
    unsigned nmi_phase_ = 0u;
};

// ============================================================================
// Procedural Zero-ROM 4-Channel NES-Style Fixed-Point Chiptune Synthesizer
// (Pulse 1, Pulse 2, Triangle Bass, 15-bit LFSR Noise — Pure Integer DSP)
// ============================================================================

enum class ClassicChiptuneBgmTrack : std::uint8_t {
    none = 0u,
    play_first_half = 1u,
    second_half = 2u,
    halftime = 3u,
    et_pk = 4u,
    boss_overdrive = 5u,
    victory = 6u,
    defeat = 7u
};

inline constexpr std::size_t kClassicChiptuneBgmTrackCount = 8u;

enum class ClassicChiptuneSfx : std::uint8_t {
    kick_thump = 0u,
    pass_blip = 1u,
    whistle_short = 2u,
    whistle_long = 3u,
    tackle_clash = 4u,
    keeper_dive_whoosh = 5u,
    keeper_catch_thud = 6u,
    post_clang = 7u,
    net_swish = 8u,
    crowd_roar_swell = 9u,
    special_shot_charge = 10u,
    menu_cursor = 11u,
    menu_confirm = 12u,
    menu_cancel = 13u,
    trophy_fanfare = 14u
};

inline constexpr std::size_t kClassicChiptuneSfxCount = 15u;

inline constexpr std::string_view classic_chiptune_bgm_name(ClassicChiptuneBgmTrack track) noexcept {
    switch (track) {
    case ClassicChiptuneBgmTrack::play_first_half: return "play_first_half";
    case ClassicChiptuneBgmTrack::second_half: return "second_half";
    case ClassicChiptuneBgmTrack::halftime: return "halftime";
    case ClassicChiptuneBgmTrack::et_pk: return "et_pk";
    case ClassicChiptuneBgmTrack::boss_overdrive: return "boss_overdrive";
    case ClassicChiptuneBgmTrack::victory: return "victory";
    case ClassicChiptuneBgmTrack::defeat: return "defeat";
    case ClassicChiptuneBgmTrack::none:
    default:
        return "none";
    }
}

inline constexpr std::string_view classic_chiptune_sfx_name(ClassicChiptuneSfx sfx) noexcept {
    switch (sfx) {
    case ClassicChiptuneSfx::kick_thump: return "kick_thump";
    case ClassicChiptuneSfx::pass_blip: return "pass_blip";
    case ClassicChiptuneSfx::whistle_short: return "whistle_short";
    case ClassicChiptuneSfx::whistle_long: return "whistle_long";
    case ClassicChiptuneSfx::tackle_clash: return "tackle_clash";
    case ClassicChiptuneSfx::keeper_dive_whoosh: return "keeper_dive_whoosh";
    case ClassicChiptuneSfx::keeper_catch_thud: return "keeper_catch_thud";
    case ClassicChiptuneSfx::post_clang: return "post_clang";
    case ClassicChiptuneSfx::net_swish: return "net_swish";
    case ClassicChiptuneSfx::crowd_roar_swell: return "crowd_roar_swell";
    case ClassicChiptuneSfx::special_shot_charge: return "special_shot_charge";
    case ClassicChiptuneSfx::menu_cursor: return "menu_cursor";
    case ClassicChiptuneSfx::menu_confirm: return "menu_confirm";
    case ClassicChiptuneSfx::menu_cancel: return "menu_cancel";
    case ClassicChiptuneSfx::trophy_fanfare: return "trophy_fanfare";
    default:
        return "unknown";
    }
}

inline constexpr std::optional<ClassicAudioCue> classic_audio_cue_for_chiptune_bgm(
    ClassicChiptuneBgmTrack track,
    std::uint8_t possession_side = 0u,
    bool story_active = false) noexcept {
    if (story_active && track == ClassicChiptuneBgmTrack::halftime) {
        return ClassicAudioCue::pre_match_briefing;
    }
    switch (track) {
    case ClassicChiptuneBgmTrack::play_first_half:
        return (possession_side == 0u)
            ? ClassicAudioCue::home_possession_bgm
            : ClassicAudioCue::away_possession_bgm;
    case ClassicChiptuneBgmTrack::second_half:
        return ClassicAudioCue::penalty_area_tension_bgm;
    case ClassicChiptuneBgmTrack::halftime:
        return ClassicAudioCue::halftime_tactics_bgm;
    case ClassicChiptuneBgmTrack::et_pk:
        return ClassicAudioCue::penalty_shootout_bgm;
    case ClassicChiptuneBgmTrack::boss_overdrive:
        return ClassicAudioCue::special_duel_bgm;
    case ClassicChiptuneBgmTrack::victory:
        return ClassicAudioCue::victory_result_bgm;
    case ClassicChiptuneBgmTrack::defeat:
        return ClassicAudioCue::defeat_result_bgm;
    case ClassicChiptuneBgmTrack::none:
    default:
        return std::nullopt;
    }
}

inline constexpr std::optional<ClassicAudioCue> classic_audio_cue_for_chiptune_sfx(
    ClassicChiptuneSfx sfx) noexcept {
    switch (sfx) {
    case ClassicChiptuneSfx::kick_thump:
        return ClassicAudioCue::ball_kick_shot;
    case ClassicChiptuneSfx::pass_blip:
        return ClassicAudioCue::ball_kick_pass;
    case ClassicChiptuneSfx::whistle_short:
        return ClassicAudioCue::referee_whistle_short;
    case ClassicChiptuneSfx::whistle_long:
        return ClassicAudioCue::referee_whistle_long;
    case ClassicChiptuneSfx::tackle_clash:
        return ClassicAudioCue::tackle_impact;
    case ClassicChiptuneSfx::keeper_dive_whoosh:
        return ClassicAudioCue::player_blow_away;
    case ClassicChiptuneSfx::keeper_catch_thud:
        return ClassicAudioCue::keeper_catch;
    case ClassicChiptuneSfx::post_clang:
        return ClassicAudioCue::goal_post_clang;
    case ClassicChiptuneSfx::net_swish:
        return std::nullopt; // Dedicated procedural net-swish timbre unless goal cheer overrides
    case ClassicChiptuneSfx::crowd_roar_swell:
        return ClassicAudioCue::crowd_goal_cheer;
    case ClassicChiptuneSfx::special_shot_charge:
        return ClassicAudioCue::special_shot_charge;
    case ClassicChiptuneSfx::menu_cursor:
        return ClassicAudioCue::menu_cursor;
    case ClassicChiptuneSfx::menu_confirm:
        return ClassicAudioCue::menu_confirm;
    case ClassicChiptuneSfx::menu_cancel:
        return ClassicAudioCue::menu_cancel;
    case ClassicChiptuneSfx::trophy_fanfare:
    default:
        return std::nullopt;
    }
}

namespace detail {

inline constexpr std::uint8_t kChiptuneRest = 0u;
inline constexpr std::uint8_t kChiptuneTie = 1u;
inline constexpr std::uint8_t kChiptuneMidiBase = 24u; // C1
inline constexpr std::uint8_t kChiptuneMidiTop = 107u; // B7

// Q4 fixed-point Hz (round(440 * 2^((midi - 69)/12) * 16)) for MIDI 24..107.
inline constexpr std::array<std::uint32_t, 84> kChiptuneMidiHzQ4 = {
    523u,   554u,   587u,   622u,   659u,   698u,   740u,   784u,   831u,   880u,   932u,   988u,
    1047u,  1109u,  1175u,  1245u,  1319u,  1397u,  1480u,  1568u,  1661u,  1760u,  1865u,  1976u,
    2093u,  2217u,  2349u,  2489u,  2637u,  2794u,  2960u,  3136u,  3322u,  3520u,  3729u,  3951u,
    4186u,  4435u,  4699u,  4978u,  5274u,  5588u,  5920u,  6272u,  6645u,  7040u,  7459u,  7902u,
    8372u,  8870u,  9397u,  9956u,  10548u, 11175u, 11840u, 12544u, 13290u, 14080u, 14917u, 15804u,
    16744u, 17740u, 18795u, 19912u, 21096u, 22351u, 23680u, 25088u, 26580u, 28160u, 29834u, 31609u,
    33488u, 35479u, 37589u, 39824u, 42192u, 44701u, 47359u, 50175u, 53159u, 56320u, 59669u, 63217u
};

inline constexpr std::uint32_t chiptune_midi_to_hz_q4(std::uint8_t midi_note) noexcept {
    if (midi_note < kChiptuneMidiBase || midi_note > kChiptuneMidiTop) {
        return 0u;
    }
    return kChiptuneMidiHzQ4[static_cast<std::size_t>(midi_note - kChiptuneMidiBase)];
}

inline constexpr std::uint32_t chiptune_hz_q4_to_phase_inc(
    std::uint32_t freq_hz_q4,
    std::uint32_t sample_rate) noexcept {
    if (freq_hz_q4 == 0u || sample_rate == 0u) {
        return 0u;
    }
    return static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(freq_hz_q4) << 28u) / static_cast<std::uint64_t>(sample_rate));
}

// Zero-mean bipolar duty tables (exact mean = 0, peak-to-peak = 8).
inline constexpr std::array<std::array<std::int8_t, 8>, 4> kChiptunePulseBipolar = {{
    {-1,  7, -1, -1, -1, -1, -1, -1}, // 12.5%
    {-2,  6,  6, -2, -2, -2, -2, -2}, // 25%
    {-4,  4,  4,  4,  4, -4, -4, -4}, // 50%
    { 2, -6, -6,  2,  2,  2,  2,  2}  // 75%
}};

// Authentic NTSC NES noise divider table (CPU cycles per LFSR shift).
inline constexpr std::array<std::uint16_t, 16> kChiptuneNoisePeriods = {
    4u, 8u, 16u, 32u, 64u, 96u, 128u, 160u,
    202u, 254u, 380u, 508u, 762u, 1016u, 2034u, 4068u
};

inline constexpr std::int16_t soft_limit_int16(std::int32_t sample) noexcept {
    // Pure integer soft-knee limiter above +/-24576 preventing harsh digital clipping.
    constexpr std::int32_t kKnee = 24576;
    if (sample > kKnee) {
        const std::int32_t excess = sample - kKnee;
        sample = kKnee + (excess / (1 + (excess / 8192)));
    } else if (sample < -kKnee) {
        const std::int32_t excess = -sample - kKnee;
        sample = -(kKnee + (excess / (1 + (excess / 8192))));
    }
    if (sample > 32767) {
        return 32767;
    }
    if (sample < -32768) {
        return -32768;
    }
    return static_cast<std::int16_t>(sample);
}

struct FixedPulseOsc {
    bool active = false;
    NesPulseDuty duty = NesPulseDuty::duty_50;
    std::uint32_t phase = 0u;
    std::uint32_t freq_q4 = 0u;
    std::uint32_t phase_inc = 0u;
    std::uint16_t vol_q8 = 0u;      // 0 .. 3840 (15 * 256)
    std::uint16_t decay_q8 = 0u;    // subtracted per 240 Hz tick
    std::uint16_t sustain_q8 = 0u;
    std::int32_t sweep_q4 = 0;      // signed Q4 Hz delta per 240 Hz tick
    std::uint32_t min_freq_q4 = 640u;
    std::uint32_t max_freq_q4 = 64000u;
    std::uint8_t vibrato_q4 = 0u;
    std::uint8_t vibrato_phase = 0u;

    void reset() noexcept {
        *this = FixedPulseOsc{};
    }

    void trigger(std::uint32_t hz_q4,
                 NesPulseDuty d,
                 std::uint8_t vol,
                 std::uint16_t decay_per_tick_q8,
                 std::uint8_t sustain_vol,
                 std::uint32_t sample_rate,
                 std::int32_t sweep_delta_q4 = 0,
                 std::uint8_t vib_q4 = 0u) noexcept {
        active = (hz_q4 > 0u && vol > 0u);
        duty = d;
        freq_q4 = hz_q4;
        vol_q8 = static_cast<std::uint16_t>(std::min<std::uint8_t>(vol, 15u)) * 256u;
        decay_q8 = decay_per_tick_q8;
        sustain_q8 = static_cast<std::uint16_t>(std::min<std::uint8_t>(sustain_vol, 15u)) * 256u;
        sweep_q4 = sweep_delta_q4;
        vibrato_q4 = vib_q4;
        vibrato_phase = 0u;
        phase_inc = chiptune_hz_q4_to_phase_inc(freq_q4, sample_rate);
    }

    void silence() noexcept {
        active = false;
        vol_q8 = 0u;
        sweep_q4 = 0;
        vibrato_q4 = 0u;
    }

    void tick_240hz(std::uint32_t sample_rate) noexcept {
        if (!active) {
            return;
        }
        if (decay_q8 > 0u && vol_q8 > sustain_q8) {
            const std::uint16_t diff = static_cast<std::uint16_t>(vol_q8 - sustain_q8);
            vol_q8 = static_cast<std::uint16_t>(vol_q8 - std::min(diff, decay_q8));
        }
        if (sweep_q4 != 0) {
            std::int64_t next_freq = static_cast<std::int64_t>(freq_q4) + static_cast<std::int64_t>(sweep_q4);
            if (next_freq < static_cast<std::int64_t>(min_freq_q4)) {
                next_freq = static_cast<std::int64_t>(min_freq_q4);
            } else if (next_freq > static_cast<std::int64_t>(max_freq_q4)) {
                next_freq = static_cast<std::int64_t>(max_freq_q4);
            }
            freq_q4 = static_cast<std::uint32_t>(next_freq);
        }
        std::int32_t eff_freq = static_cast<std::int32_t>(freq_q4);
        if (vibrato_q4 > 0u) {
            static constexpr std::array<std::int8_t, 8> kVibWave = {0, 1, 2, 1, 0, -1, -2, -1};
            vibrato_phase = static_cast<std::uint8_t>((vibrato_phase + 1u) & 7u);
            eff_freq += static_cast<std::int32_t>(kVibWave[vibrato_phase]) * static_cast<std::int32_t>(vibrato_q4);
            if (eff_freq < 320) {
                eff_freq = 320;
            }
        }
        phase_inc = chiptune_hz_q4_to_phase_inc(static_cast<std::uint32_t>(eff_freq), sample_rate);
    }

    std::int32_t step() noexcept {
        if (!active || vol_q8 < 128u || phase_inc == 0u) {
            return 0;
        }
        phase += phase_inc;
        const std::size_t duty_idx = static_cast<std::size_t>(duty) & 3u;
        const std::size_t step_idx = static_cast<std::size_t>(phase >> 29u) & 7u;
        const std::int32_t env = static_cast<std::int32_t>((vol_q8 + 128u) >> 8u);
        return static_cast<std::int32_t>(kChiptunePulseBipolar[duty_idx][step_idx]) * env;
    }
};

struct FixedTriangleOsc {
    bool gated = false;
    std::uint32_t phase = 0u;
    std::uint32_t freq_q4 = 0u;
    std::uint32_t phase_inc = 0u;
    std::int32_t sweep_q4 = 0;
    std::uint16_t declick_q8 = 0u;

    void reset() noexcept {
        *this = FixedTriangleOsc{};
    }

    void trigger(std::uint32_t hz_q4, std::uint32_t sample_rate, std::int32_t sweep_delta_q4 = 0) noexcept {
        gated = (hz_q4 > 0u);
        freq_q4 = hz_q4;
        sweep_q4 = sweep_delta_q4;
        phase_inc = chiptune_hz_q4_to_phase_inc(freq_q4, sample_rate);
    }

    void silence() noexcept {
        gated = false;
        sweep_q4 = 0;
    }

    void tick_240hz(std::uint32_t sample_rate) noexcept {
        if (!gated || sweep_q4 == 0) {
            return;
        }
        std::int64_t next_freq = static_cast<std::int64_t>(freq_q4) + static_cast<std::int64_t>(sweep_q4);
        if (next_freq < 480) {
            next_freq = 480;
        } else if (next_freq > 48000) {
            next_freq = 48000;
        }
        freq_q4 = static_cast<std::uint32_t>(next_freq);
        phase_inc = chiptune_hz_q4_to_phase_inc(freq_q4, sample_rate);
    }

    std::int32_t step() noexcept {
        if (gated && freq_q4 > 0u) {
            declick_q8 = static_cast<std::uint16_t>(std::min<std::uint16_t>(256u, static_cast<std::uint16_t>(declick_q8 + 8u)));
        } else if (declick_q8 > 0u) {
            declick_q8 = static_cast<std::uint16_t>(declick_q8 >= 8u ? declick_q8 - 8u : 0u);
        }
        if (declick_q8 == 0u || phase_inc == 0u) {
            return 0;
        }
        phase += phase_inc;
        const std::uint32_t idx = (phase >> 27u) & 31u;
        const std::int32_t tri = (idx < 16u)
            ? (static_cast<std::int32_t>(idx) * 2 - 15)
            : (static_cast<std::int32_t>(31u - idx) * 2 - 15);
        return (tri * static_cast<std::int32_t>(declick_q8)) >> 5;
    }
};

struct FixedNoiseOsc {
    bool active = false;
    bool short_mode = false;
    std::uint8_t period_index = 4u;
    std::uint16_t lfsr = 1u;
    std::uint32_t cycle_accum = 0u;
    std::uint16_t vol_q8 = 0u;
    std::uint16_t decay_q8 = 0u;
    std::uint16_t sustain_q8 = 0u;

    void reset() noexcept {
        active = false;
        short_mode = false;
        period_index = 4u;
        lfsr = 1u;
        cycle_accum = 0u;
        vol_q8 = 0u;
        decay_q8 = 0u;
        sustain_q8 = 0u;
    }

    void trigger(std::uint8_t p_idx,
                 bool is_short,
                 std::uint8_t vol,
                 std::uint16_t decay_per_tick_q8,
                 std::uint8_t sustain_vol = 0u) noexcept {
        active = (vol > 0u);
        short_mode = is_short;
        period_index = static_cast<std::uint8_t>(p_idx & 15u);
        vol_q8 = static_cast<std::uint16_t>(std::min<std::uint8_t>(vol, 15u)) * 256u;
        decay_q8 = decay_per_tick_q8;
        sustain_q8 = static_cast<std::uint16_t>(std::min<std::uint8_t>(sustain_vol, 15u)) * 256u;
        if (lfsr == 0u) {
            lfsr = 1u;
        }
    }

    void silence() noexcept {
        active = false;
        vol_q8 = 0u;
    }

    void tick_240hz() noexcept {
        if (!active) {
            return;
        }
        if (decay_q8 > 0u && vol_q8 > sustain_q8) {
            const std::uint16_t diff = static_cast<std::uint16_t>(vol_q8 - sustain_q8);
            vol_q8 = static_cast<std::uint16_t>(vol_q8 - std::min(diff, decay_q8));
        }
    }

    std::int32_t step(std::uint32_t sample_rate) noexcept {
        if (!active || vol_q8 < 128u || sample_rate == 0u) {
            return 0;
        }
        const std::uint32_t period = static_cast<std::uint32_t>(kChiptuneNoisePeriods[period_index & 15u]);
        const std::uint32_t threshold = sample_rate * period;
        cycle_accum += 1789773u;
        std::uint32_t clocks = 0u;
        while (cycle_accum >= threshold && clocks < 16u) {
            cycle_accum -= threshold;
            ++clocks;
            const std::uint16_t tap = short_mode
                ? static_cast<std::uint16_t>((lfsr >> 6u) & 1u)
                : static_cast<std::uint16_t>((lfsr >> 1u) & 1u);
            const std::uint16_t fb = static_cast<std::uint16_t>((lfsr & 1u) ^ tap);
            lfsr = static_cast<std::uint16_t>((lfsr >> 1u) | (fb << 14u));
            if (lfsr == 0u) {
                lfsr = 1u;
            }
        }
        if (cycle_accum >= threshold) {
            cycle_accum %= threshold;
        }
        const std::int32_t env = static_cast<std::int32_t>((vol_q8 + 128u) >> 8u);
        return ((lfsr & 1u) == 0u ? 6 : -6) * env;
    }
};

enum class ChiptuneNoiseDrum : std::uint8_t {
    none = 0u,
    hat_closed = 1u,
    hat_open = 2u,
    snare = 3u,
    crash = 4u,
    kick_noise = 5u,
    rim_tick = 6u,
    metal_buzz = 7u
};

struct ChiptuneBgmPulseNote {
    std::uint8_t note = kChiptuneRest;
    NesPulseDuty duty = NesPulseDuty::duty_50;
    std::uint8_t vol = 10u;
    std::uint16_t decay_q8 = 48u;
    std::uint8_t sustain = 3u;
    std::uint8_t vibrato_q4 = 0u;
};

struct ChiptuneBgmStep {
    ChiptuneBgmPulseNote p1{};
    ChiptuneBgmPulseNote p2{};
    std::uint8_t tri_note = kChiptuneRest;
    ChiptuneNoiseDrum noise = ChiptuneNoiseDrum::none;
};

struct ChiptuneBgmSequence {
    std::uint32_t step_300ths = 30u; // Exact integer samples at both 44100 and 48000 Hz
    std::vector<ChiptuneBgmStep> intro_steps{};
    std::vector<ChiptuneBgmStep> loop_steps{};
};

inline void append_chiptune_phrase(
    std::vector<ChiptuneBgmStep>& dest,
    const std::vector<std::uint8_t>& p1_notes,
    NesPulseDuty p1_duty,
    std::uint8_t p1_vol,
    std::uint16_t p1_decay_q8,
    std::uint8_t p1_sustain,
    std::uint8_t p1_vib_q4,
    const std::vector<std::uint8_t>& p2_notes,
    NesPulseDuty p2_duty,
    std::uint8_t p2_vol,
    std::uint16_t p2_decay_q8,
    std::uint8_t p2_sustain,
    const std::vector<std::uint8_t>& tri_notes,
    const std::vector<ChiptuneNoiseDrum>& noise_hits) {
    const std::size_t count = p1_notes.size();
    dest.reserve(dest.size() + count);
    for (std::size_t i = 0u; i < count; ++i) {
        ChiptuneBgmStep st{};
        st.p1 = {p1_notes[i], p1_duty, p1_vol, p1_decay_q8, p1_sustain, p1_vib_q4};
        st.p2 = {p2_notes[i], p2_duty, p2_vol, p2_decay_q8, p2_sustain, 0u};
        st.tri_note = tri_notes[i];
        st.noise = noise_hits[i];
        dest.push_back(st);
    }
}

namespace cnotes {
inline constexpr std::uint8_t R_ = kChiptuneRest;
inline constexpr std::uint8_t T_ = kChiptuneTie;
inline constexpr std::uint8_t C2 = 36u, Cs2 = 37u, D2 = 38u, Ds2 = 39u, E2 = 40u, F2 = 41u;
inline constexpr std::uint8_t Fs2 = 42u, G2 = 43u, Gs2 = 44u, A2 = 45u, As2 = 46u, B2 = 47u;
inline constexpr std::uint8_t C3 = 48u, Cs3 = 49u, D3 = 50u, Ds3 = 51u, E3 = 52u, F3 = 53u;
inline constexpr std::uint8_t Fs3 = 54u, G3 = 55u, Gs3 = 56u, A3 = 57u, As3 = 58u, B3 = 59u;
inline constexpr std::uint8_t C4 = 60u, Cs4 = 61u, D4 = 62u, Ds4 = 63u, E4 = 64u, F4 = 65u;
inline constexpr std::uint8_t Fs4 = 66u, G4 = 67u, Gs4 = 68u, A4 = 69u, As4 = 70u, B4 = 71u;
inline constexpr std::uint8_t C5 = 72u, Cs5 = 73u, D5 = 74u, Ds5 = 75u, E5 = 76u, F5 = 77u;
inline constexpr std::uint8_t Fs5 = 78u, G5 = 79u, Gs5 = 80u, A5 = 81u, As5 = 82u, B5 = 83u;
inline constexpr std::uint8_t C6 = 84u;
} // namespace cnotes

inline ChiptuneBgmSequence build_chiptune_bgm_sequence(ClassicChiptuneBgmTrack track) {
    using namespace cnotes;
    constexpr auto N0 = ChiptuneNoiseDrum::none;
    constexpr auto HC = ChiptuneNoiseDrum::hat_closed;
    constexpr auto HO = ChiptuneNoiseDrum::hat_open;
    constexpr auto SN = ChiptuneNoiseDrum::snare;
    constexpr auto CR = ChiptuneNoiseDrum::crash;
    constexpr auto KN = ChiptuneNoiseDrum::kick_noise;
    constexpr auto RM = ChiptuneNoiseDrum::rim_tick;
    constexpr auto MB = ChiptuneNoiseDrum::metal_buzz;

    ChiptuneBgmSequence seq{};
    switch (track) {
    case ClassicChiptuneBgmTrack::play_first_half: {
        seq.step_300ths = 30u; // 150 BPM upbeat stadium march
        append_chiptune_phrase(seq.intro_steps,
            {E4, G4, B4, E5, Fs5, G5, B5, R_, G5, Fs5, E5, D5, E5, T_, B4, R_},
            NesPulseDuty::duty_50, 12u, 48u, 4u, 2u,
            {B3, E4, G4, B4, D5, E5, G5, R_, E5, D5, C5, B4, B4, T_, G4, R_},
            NesPulseDuty::duty_25, 9u, 52u, 3u,
            {E3, R_, G3, R_, B3, R_, E3, B2, C3, R_, G2, R_, E3, B2, G2, B2},
            {CR, N0, HC, N0, SN, N0, HC, SN, KN, N0, HC, N0, SN, HC, SN, CR});
        append_chiptune_phrase(seq.loop_steps,
            {E5, T_, B4, D5, E5, T_, Fs5, G5, Fs5, T_, D5, B4, D5, T_, B4, R_},
            NesPulseDuty::duty_50, 12u, 44u, 5u, 2u,
            {G4, B4, E5, B4, G4, B4, E5, B4, Fs4, A4, D5, A4, Fs4, A4, D5, A4},
            NesPulseDuty::duty_12_5, 8u, 72u, 2u,
            {E3, E3, E4, E3, E3, E3, G3, B3, D3, D3, D4, D3, D3, D3, Fs3, A3},
            {KN, HC, HC, HC, SN, HC, HO, HC, KN, HC, HC, HC, SN, HC, SN, HC});
        append_chiptune_phrase(seq.loop_steps,
            {C5, T_, D5, E5, G5, T_, Fs5, E5, D5, T_, E5, Fs5, B4, T_, Fs5, R_},
            NesPulseDuty::duty_25, 13u, 44u, 5u, 2u,
            {E4, G4, C5, G4, E4, G4, C5, G4, Fs4, B4, D5, B4, Fs4, B4, Ds5, B4},
            NesPulseDuty::duty_25, 9u, 68u, 2u,
            {C3, C3, C4, C3, C3, C3, G2, C3, B2, B2, B3, B2, B2, Cs3, Ds3, B2},
            {KN, HC, HC, HC, SN, HC, HO, HC, SN, HC, HC, HC, SN, SN, SN, CR});
        append_chiptune_phrase(seq.loop_steps,
            {G5, T_, Fs5, E5, D5, T_, B4, G4, A4, T_, B4, C5, B4, T_, G4, R_},
            NesPulseDuty::duty_50, 12u, 44u, 5u, 2u,
            {B4, E5, G5, E5, B4, D5, G5, D5, C5, E5, A5, E5, B4, Ds5, Fs5, Ds5},
            NesPulseDuty::duty_12_5, 8u, 72u, 2u,
            {E3, E3, E4, E3, G2, G2, G3, G2, A2, A2, A3, A2, B2, B2, Fs3, B2},
            {CR, HC, HC, HC, SN, HC, HC, HC, KN, HC, HO, HC, SN, HC, SN, HC});
        append_chiptune_phrase(seq.loop_steps,
            {E5, G5, Fs5, D5, E5, B4, C5, D5, E5, T_, Fs5, G5, Fs5, T_, E5, R_},
            NesPulseDuty::duty_25, 13u, 40u, 5u, 3u,
            {G4, B4, A4, Fs4, G4, E4, E4, Fs4, G4, B4, A4, B4, Ds5, B4, G4, E4},
            NesPulseDuty::duty_25, 9u, 64u, 2u,
            {C3, G2, D3, A2, E3, B2, A2, B2, C3, C4, D3, D4, B2, Fs2, E2, B2},
            {KN, HC, SN, HC, KN, HC, SN, HC, KN, HC, SN, HC, SN, SN, SN, CR});
        break;
    }
    case ClassicChiptuneBgmTrack::second_half: {
        seq.step_300ths = 27u; // 166.7 BPM urgent driving tension
        append_chiptune_phrase(seq.intro_steps,
            {Cs5, R_, D5, R_, Ds5, R_, E5, Gs5},
            NesPulseDuty::duty_12_5, 13u, 48u, 4u, 2u,
            {Gs4, R_, A4, R_, As4, R_, B4, E5},
            NesPulseDuty::duty_25, 10u, 56u, 3u,
            {Cs3, Cs3, D3, D3, Ds3, Ds3, E3, Gs3},
            {SN, N0, SN, N0, SN, SN, CR, SN});
        for (int rep = 0; rep < 2; ++rep) {
            append_chiptune_phrase(seq.loop_steps,
                {Cs5, Cs5, Gs5, Cs5, D5, D5, A5, D5, Cs5, Cs5, Gs5, E5, Ds5, D5, Cs5, B4},
                NesPulseDuty::duty_12_5, 13u, 52u, 4u, 2u,
                {Gs4, E4, Cs5, E4, A4, Fs4, D5, Fs4, Gs4, E4, Cs5, Gs4, Fs4, A4, Gs4, Fs4},
                NesPulseDuty::duty_25, 9u, 68u, 2u,
                {Cs3, Cs3, Cs4, Cs3, D3, D3, D4, D3, Cs3, Cs3, Cs4, Cs3, B2, A2, Gs2, Fs2},
                {KN, SN, HC, SN, KN, SN, HO, SN, KN, SN, HC, SN, SN, SN, SN, CR});
            append_chiptune_phrase(seq.loop_steps,
                {A4, T_, B4, Cs5, E5, T_, Ds5, Cs5, B4, T_, Cs5, Ds5, Gs5, T_, E5, R_},
                NesPulseDuty::duty_25, 13u, 44u, 5u, 3u,
                {E4, A4, Cs5, A4, E4, Gs4, Cs5, Gs4, Ds4, Fs4, B4, Fs4, E4, Gs4, B4, Gs4},
                NesPulseDuty::duty_12_5, 9u, 68u, 2u,
                {A2, A3, A2, A3, Gs2, Gs3, Gs2, Gs3, B2, B3, B2, B3, E2, E3, Gs2, B2},
                {KN, HC, SN, HC, KN, HC, SN, HC, KN, HC, SN, HC, SN, SN, CR, SN});
        }
        break;
    }
    case ClassicChiptuneBgmTrack::halftime: {
        seq.step_300ths = 40u; // 112.5 BPM warm tactical groove
        append_chiptune_phrase(seq.intro_steps,
            {F4, T_, A4, T_, C5, T_, A4, R_},
            NesPulseDuty::duty_50, 10u, 36u, 5u, 2u,
            {C4, F4, A4, F4, C4, F4, A4, F4},
            NesPulseDuty::duty_25, 6u, 52u, 2u,
            {F3, R_, C3, R_, F3, R_, A3, R_},
            {RM, N0, RM, N0, RM, N0, HC, N0});
        for (int rep = 0; rep < 2; ++rep) {
            append_chiptune_phrase(seq.loop_steps,
                {A4, T_, G4, F4, G4, T_, A4, R_, As4, T_, A4, G4, A4, T_, F4, R_},
                NesPulseDuty::duty_50, 10u, 32u, 5u, 2u,
                {C4, F4, A4, F4, C4, E4, G4, E4, D4, F4, As4, F4, C4, F4, A4, F4},
                NesPulseDuty::duty_25, 7u, 56u, 2u,
                {F3, R_, C3, R_, C3, R_, G2, R_, As2, R_, F2, R_, F3, R_, C3, R_},
                {KN, N0, HC, N0, RM, N0, HC, N0, KN, N0, HC, N0, RM, N0, HC, N0});
            append_chiptune_phrase(seq.loop_steps,
                {D5, T_, C5, As4, C5, T_, A4, F4, G4, T_, A4, G4, F4, T_, C5, R_},
                NesPulseDuty::duty_50, 10u, 32u, 5u, 2u,
                {F4, As4, D5, As4, F4, A4, C5, A4, E4, G4, C5, G4, F4, A4, C5, A4},
                NesPulseDuty::duty_25, 7u, 56u, 2u,
                {As2, R_, F3, R_, A2, R_, F3, R_, C3, R_, G2, R_, F3, R_, C3, F2},
                {KN, N0, HC, N0, RM, N0, HC, N0, KN, N0, HC, N0, SN, N0, RM, HC});
        }
        break;
    }
    case ClassicChiptuneBgmTrack::et_pk: {
        seq.step_300ths = 34u; // 132.4 BPM heartbeat suspense
        append_chiptune_phrase(seq.intro_steps,
            {E4, R_, R_, E4, R_, R_, G4, R_},
            NesPulseDuty::duty_12_5, 11u, 60u, 3u, 0u,
            {B3, R_, R_, B3, R_, R_, E4, R_},
            NesPulseDuty::duty_25, 8u, 64u, 2u,
            {E2, R_, E2, R_, E2, R_, B2, R_},
            {KN, N0, N0, KN, N0, N0, SN, N0});
        for (int rep = 0; rep < 3; ++rep) {
            append_chiptune_phrase(seq.loop_steps,
                {E4, R_, G4, R_, Fs4, R_, B4, R_, C5, R_, B4, A4, B4, T_, Ds5, R_},
                NesPulseDuty::duty_25, 11u, 56u, 3u, 2u,
                {B3, E4, B3, E4, B3, Ds4, B3, Ds4, C4, E4, C4, E4, B3, Ds4, Fs4, Ds4},
                NesPulseDuty::duty_12_5, 7u, 72u, 2u,
                {E2, E2, E3, E2, B2, B2, B3, B2, C3, C3, C4, C3, B2, B2, Fs2, B2},
                {KN, HC, KN, HC, SN, HC, KN, HC, KN, HC, KN, HC, SN, HC, SN, RM});
        }
        break;
    }
    case ClassicChiptuneBgmTrack::boss_overdrive: {
        seq.step_300ths = 24u; // 187.5 BPM blazing non-Original Boss Moment overdrive
        append_chiptune_phrase(seq.intro_steps,
            {E5, Ds5, E5, G5, A5, B5, C6, R_, B5, A5, G5, Fs5, E5, G5, B5, E5},
            NesPulseDuty::duty_50, 14u, 48u, 5u, 3u,
            {A4, Gs4, A4, C5, E5, Gs5, A5, R_, G5, F5, E5, D5, C5, E5, Gs5, B4},
            NesPulseDuty::duty_25, 10u, 56u, 3u,
            {A2, A2, C3, C3, E3, E3, A3, A2, G2, G2, F2, F2, E2, E3, B2, E2},
            {CR, SN, MB, SN, CR, SN, MB, CR, KN, SN, MB, SN, CR, SN, SN, CR});
        for (int rep = 0; rep < 2; ++rep) {
            append_chiptune_phrase(seq.loop_steps,
                {A5, T_, E5, F5, G5, T_, F5, E5, D5, T_, E5, F5, E5, T_, B4, R_},
                NesPulseDuty::duty_50, 14u, 44u, 5u, 3u,
                {A4, C5, E5, C5, G4, B4, D5, B4, F4, A4, D5, A4, E4, Gs4, B4, Gs4},
                NesPulseDuty::duty_12_5, 10u, 68u, 2u,
                {A2, A3, A2, A3, G2, G3, G2, G3, F2, F3, F2, F3, E2, E3, E2, Gs2},
                {CR, HC, SN, MB, KN, HC, SN, HC, KN, HC, SN, MB, SN, HC, SN, SN});
            append_chiptune_phrase(seq.loop_steps,
                {C5, T_, D5, E5, A5, T_, G5, F5, E5, T_, D5, C5, B4, T_, Gs5, R_},
                NesPulseDuty::duty_25, 14u, 44u, 5u, 3u,
                {C4, E4, G4, E4, F4, A4, C5, A4, E4, A4, C5, A4, E4, Gs4, B4, E5},
                NesPulseDuty::duty_25, 10u, 64u, 2u,
                {C3, C4, C3, C4, F2, F3, F2, F3, A2, A3, E2, A2, E2, E3, B2, E3},
                {KN, HC, SN, MB, KN, HC, SN, HC, KN, HC, SN, MB, SN, SN, CR, SN});
        }
        break;
    }
    case ClassicChiptuneBgmTrack::victory: {
        seq.step_300ths = 30u; // 150 BPM triumphant stadium victory
        append_chiptune_phrase(seq.intro_steps,
            {G4, T_, B4, T_, D5, T_, G5, T_, Fs5, G5, A5, T_, B5, T_, D5, R_},
            NesPulseDuty::duty_50, 13u, 40u, 6u, 2u,
            {D4, T_, G4, T_, B4, T_, D5, T_, D5, E5, Fs5, T_, G5, T_, B4, R_},
            NesPulseDuty::duty_25, 10u, 44u, 4u,
            {G2, G2, D3, T_, G2, G2, B2, T_, D3, D3, Fs3, D3, G3, T_, D3, G2},
            {CR, N0, HC, N0, CR, N0, HC, N0, SN, SN, HC, SN, CR, HC, SN, CR});
        for (int rep = 0; rep < 2; ++rep) {
            append_chiptune_phrase(seq.loop_steps,
                {G5, T_, Fs5, E5, D5, T_, B4, D5, E5, T_, Fs5, G5, Fs5, T_, D5, R_},
                NesPulseDuty::duty_50, 12u, 44u, 5u, 2u,
                {B4, D5, G5, D5, B4, D5, G5, D5, C5, E5, G5, E5, A4, D5, Fs5, D5},
                NesPulseDuty::duty_25, 8u, 64u, 3u,
                {G3, R_, G3, D3, G3, R_, B2, D3, C3, R_, C3, G2, D3, R_, D3, A2},
                {CR, HC, HC, HC, SN, HC, HO, HC, KN, HC, HC, HC, SN, HC, SN, HC});
        }
        break;
    }
    case ClassicChiptuneBgmTrack::defeat: {
        seq.step_300ths = 46u; // 97.8 BPM somber reflective minor
        append_chiptune_phrase(seq.intro_steps,
            {A4, T_, G4, T_, F4, T_, E4, R_},
            NesPulseDuty::duty_50, 9u, 32u, 4u, 1u,
            {D4, T_, C4, T_, D4, T_, Cs4, R_},
            NesPulseDuty::duty_25, 6u, 36u, 3u,
            {D3, R_, C3, R_, As2, R_, A2, R_},
            {RM, N0, N0, N0, RM, N0, SN, N0});
        for (int rep = 0; rep < 2; ++rep) {
            append_chiptune_phrase(seq.loop_steps,
                {F4, T_, E4, D4, E4, T_, C4, R_, D4, T_, C4, As3, A3, T_, E4, R_},
                NesPulseDuty::duty_50, 9u, 28u, 4u, 1u,
                {A3, D4, F4, D4, G3, C4, E4, C4, F3, As3, D4, As3, E3, A3, Cs4, A3},
                NesPulseDuty::duty_12_5, 6u, 44u, 2u,
                {D3, R_, A2, R_, C3, R_, G2, R_, As2, R_, F2, R_, A2, R_, E2, R_},
                {RM, N0, N0, N0, RM, N0, N0, N0, RM, N0, N0, N0, RM, N0, HC, N0});
        }
        break;
    }
    case ClassicChiptuneBgmTrack::none:
    default:
        break;
    }
    return seq;
}

struct ChiptuneSfxFrame {
    bool set_p1 = false;
    bool p1_on = false;
    std::uint32_t p1_hz_q4 = 0u;
    NesPulseDuty p1_duty = NesPulseDuty::duty_50;
    std::uint8_t p1_vol = 12u;
    std::uint16_t p1_decay_q8 = 0u;
    std::int32_t p1_sweep_q4 = 0;

    bool set_p2 = false;
    bool p2_on = false;
    std::uint32_t p2_hz_q4 = 0u;
    NesPulseDuty p2_duty = NesPulseDuty::duty_25;
    std::uint8_t p2_vol = 10u;
    std::uint16_t p2_decay_q8 = 0u;
    std::int32_t p2_sweep_q4 = 0;

    bool set_tri = false;
    bool tri_on = false;
    std::uint32_t tri_hz_q4 = 0u;
    std::int32_t tri_sweep_q4 = 0;

    bool set_noise = false;
    bool noise_on = false;
    bool noise_short = false;
    std::uint8_t noise_period = 4u;
    std::uint8_t noise_vol = 12u;
    std::uint16_t noise_decay_q8 = 0u;
};

inline std::vector<ChiptuneSfxFrame> build_chiptune_sfx_frames(ClassicChiptuneSfx sfx) {
    std::vector<ChiptuneSfxFrame> f;
    switch (sfx) {
    case ClassicChiptuneSfx::kick_thump: {
        f.resize(9u);
        // Punchy low triangle pitch drop + brief pulse click + thump noise
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz_q4 = 380u * 16u; f[0].p1_duty = NesPulseDuty::duty_25;
        f[0].p1_vol = 11u; f[0].p1_decay_q8 = 220u; f[0].p1_sweep_q4 = -180;
        f[0].set_tri = true; f[0].tri_on = true; f[0].tri_hz_q4 = 290u * 16u; f[0].tri_sweep_q4 = -140;
        f[0].set_noise = true; f[0].noise_on = true; f[0].noise_short = false; f[0].noise_period = 9u;
        f[0].noise_vol = 13u; f[0].noise_decay_q8 = 160u;
        f[3].set_p1 = true; f[3].p1_on = false;
        f[5].set_noise = true; f[5].noise_on = true; f[5].noise_period = 12u; f[5].noise_vol = 6u; f[5].noise_decay_q8 = 180u;
        f[8].set_tri = true; f[8].tri_on = false;
        f[8].set_noise = true; f[8].noise_on = false;
        break;
    }
    case ClassicChiptuneSfx::pass_blip: {
        f.resize(6u);
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz_q4 = 560u * 16u; f[0].p1_duty = NesPulseDuty::duty_25;
        f[0].p1_vol = 11u; f[0].p1_decay_q8 = 120u; f[0].p1_sweep_q4 = 160;
        f[0].set_tri = true; f[0].tri_on = true; f[0].tri_hz_q4 = 240u * 16u; f[0].tri_sweep_q4 = -120;
        f[2].set_p1 = true; f[2].p1_on = true; f[2].p1_hz_q4 = 840u * 16u; f[2].p1_duty = NesPulseDuty::duty_12_5;
        f[2].p1_vol = 9u; f[2].p1_decay_q8 = 200u; f[2].p1_sweep_q4 = -80;
        f[4].set_tri = true; f[4].tri_on = false;
        f[5].set_p1 = true; f[5].p1_on = false;
        break;
    }
    case ClassicChiptuneSfx::whistle_short: {
        f.resize(14u);
        for (std::size_t i = 0u; i < 14u; ++i) {
            const std::uint32_t trill_hz = (i % 2u == 0u) ? 2660u : 2840u;
            const std::uint8_t vol = (i < 10u) ? 12u : static_cast<std::uint8_t>(12u - (i - 9u) * 3u);
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz_q4 = trill_hz * 16u;
            f[i].p1_duty = NesPulseDuty::duty_50; f[i].p1_vol = vol;
            f[i].set_p2 = true; f[i].p2_on = true; f[i].p2_hz_q4 = (trill_hz - 35u) * 16u;
            f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = static_cast<std::uint8_t>(vol / 2u);
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false;
            f[i].noise_period = 1u; f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(1, static_cast<int>(vol) / 3));
        }
        break;
    }
    case ClassicChiptuneSfx::whistle_long: {
        f.resize(36u);
        for (std::size_t i = 0u; i < 36u; ++i) {
            if (i >= 16u && i <= 19u) {
                f[i].set_p1 = true; f[i].p1_on = false;
                f[i].set_p2 = true; f[i].p2_on = false;
                f[i].set_noise = true; f[i].noise_on = false;
                continue;
            }
            const std::uint32_t trill_hz = (i % 2u == 0u) ? 2640u : 2830u;
            const std::uint8_t vol = (i >= 30u)
                ? static_cast<std::uint8_t>(std::max<int>(2, 12 - static_cast<int>(i - 30u) * 2))
                : std::uint8_t{12u};
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz_q4 = trill_hz * 16u;
            f[i].p1_duty = NesPulseDuty::duty_50; f[i].p1_vol = vol;
            f[i].set_p2 = true; f[i].p2_on = true; f[i].p2_hz_q4 = (trill_hz + 38u) * 16u;
            f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = static_cast<std::uint8_t>(vol / 2u);
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false;
            f[i].noise_period = 2u; f[i].noise_vol = 4u;
        }
        break;
    }
    case ClassicChiptuneSfx::tackle_clash: {
        f.resize(12u);
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz_q4 = 185u * 16u; f[0].p1_duty = NesPulseDuty::duty_12_5;
        f[0].p1_vol = 12u; f[0].p1_decay_q8 = 180u; f[0].p1_sweep_q4 = -90;
        f[0].set_tri = true; f[0].tri_on = true; f[0].tri_hz_q4 = 210u * 16u; f[0].tri_sweep_q4 = -110;
        for (std::size_t i = 0u; i < 12u; ++i) {
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = (i < 2u);
            f[i].noise_period = static_cast<std::uint8_t>(std::min<std::size_t>(13u, 6u + i / 2u));
            f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(2, 15 - static_cast<int>(i)));
            if (i == 6u) {
                f[i].set_p1 = true; f[i].p1_on = false;
                f[i].set_tri = true; f[i].tri_on = false;
            }
        }
        break;
    }
    case ClassicChiptuneSfx::keeper_dive_whoosh: {
        f.resize(16u);
        f[0].set_p2 = true; f[0].p2_on = true; f[0].p2_hz_q4 = 480u * 16u; f[0].p2_duty = NesPulseDuty::duty_12_5;
        f[0].p2_vol = 8u; f[0].p2_decay_q8 = 85u; f[0].p2_sweep_q4 = -75;
        for (std::size_t i = 0u; i < 16u; ++i) {
            const std::uint8_t period = (i < 6u)
                ? static_cast<std::uint8_t>(10u - i)
                : static_cast<std::uint8_t>(std::min<std::size_t>(12u, 4u + (i - 6u)));
            const std::uint8_t vol = (i < 5u)
                ? static_cast<std::uint8_t>(6u + i * 2u)
                : static_cast<std::uint8_t>(std::max<int>(1, 14 - static_cast<int>(i - 5u)));
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false;
            f[i].noise_period = period; f[i].noise_vol = vol;
        }
        break;
    }
    case ClassicChiptuneSfx::keeper_catch_thud: {
        f.resize(9u);
        f[0].set_tri = true; f[0].tri_on = true; f[0].tri_hz_q4 = 185u * 16u; f[0].tri_sweep_q4 = -95;
        for (std::size_t i = 0u; i < 9u; ++i) {
            f[i].set_noise = true; f[i].noise_on = (i < 6u); f[i].noise_short = false;
            f[i].noise_period = static_cast<std::uint8_t>(8u + i / 2u);
            f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(1, 13 - static_cast<int>(i) * 2));
        }
        f[7].set_tri = true; f[7].tri_on = false;
        break;
    }
    case ClassicChiptuneSfx::post_clang: {
        f.resize(24u);
        for (std::size_t i = 0u; i < 24u; ++i) {
            const std::uint8_t vol = static_cast<std::uint8_t>(std::max<int>(1, 14 - static_cast<int>((i * 13u) / 24u)));
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz_q4 = 892u * 16u;
            f[i].p1_duty = NesPulseDuty::duty_12_5; f[i].p1_vol = vol;
            f[i].set_p2 = true; f[i].p2_on = true; f[i].p2_hz_q4 = 1317u * 16u;
            f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = vol;
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = true;
            f[i].noise_period = 3u; f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(1, static_cast<int>(vol) / 2));
        }
        break;
    }
    case ClassicChiptuneSfx::net_swish: {
        f.resize(16u);
        f[0].set_tri = true; f[0].tri_on = true; f[0].tri_hz_q4 = 150u * 16u; f[0].tri_sweep_q4 = -50;
        f[4].set_tri = true; f[4].tri_on = false;
        for (std::size_t i = 0u; i < 16u; ++i) {
            const std::uint8_t vol = (i < 4u)
                ? static_cast<std::uint8_t>(7u + i * 2u)
                : static_cast<std::uint8_t>(std::max<int>(1, 13 - static_cast<int>(i - 4u)));
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false;
            f[i].noise_period = static_cast<std::uint8_t>(std::min<std::size_t>(9u, 2u + i / 2u));
            f[i].noise_vol = vol;
        }
        break;
    }
    case ClassicChiptuneSfx::crowd_roar_swell: {
        f.resize(44u);
        static constexpr std::array<std::uint32_t, 4> kFanfareHz = {523u, 659u, 784u, 1047u};
        for (std::size_t i = 0u; i < 44u; ++i) {
            std::uint8_t nvol = 14u;
            if (i < 8u) {
                nvol = static_cast<std::uint8_t>(5u + i);
            } else if (i >= 24u) {
                nvol = static_cast<std::uint8_t>(std::max<int>(1, 14 - static_cast<int>((i - 24u) * 13u / 20u)));
            }
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false;
            f[i].noise_period = static_cast<std::uint8_t>((i % 3u == 0u) ? 5u : 6u);
            f[i].noise_vol = nvol;

            const std::size_t idx = std::min<std::size_t>(i / 6u, 3u);
            const std::uint8_t pvol = (i < 32u)
                ? static_cast<std::uint8_t>(std::max<int>(2, 11 - static_cast<int>(i / 4u)))
                : std::uint8_t{0u};
            f[i].set_p1 = true; f[i].p1_on = (pvol > 0u); f[i].p1_hz_q4 = kFanfareHz[idx] * 16u;
            f[i].p1_duty = NesPulseDuty::duty_50; f[i].p1_vol = pvol;
            f[i].set_p2 = true; f[i].p2_on = (pvol > 0u); f[i].p2_hz_q4 = (kFanfareHz[idx] * 3u / 2u) * 16u;
            f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = static_cast<std::uint8_t>(pvol / 2u);
        }
        break;
    }
    case ClassicChiptuneSfx::special_shot_charge: {
        f.resize(28u);
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz_q4 = 220u * 16u; f[0].p1_duty = NesPulseDuty::duty_12_5;
        f[0].p1_vol = 12u; f[0].p1_sweep_q4 = 95;
        f[0].set_p2 = true; f[0].p2_on = true; f[0].p2_hz_q4 = 330u * 16u; f[0].p2_duty = NesPulseDuty::duty_25;
        f[0].p2_vol = 10u; f[0].p2_sweep_q4 = 140;
        f[0].set_tri = true; f[0].tri_on = true; f[0].tri_hz_q4 = 110u * 16u; f[0].tri_sweep_q4 = 55;
        for (std::size_t i = 0u; i < 28u; ++i) {
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = true;
            f[i].noise_period = static_cast<std::uint8_t>(std::max<int>(2, 10 - static_cast<int>(i / 3u)));
            f[i].noise_vol = static_cast<std::uint8_t>(std::min<std::size_t>(12u, 4u + i / 3u));
        }
        break;
    }
    case ClassicChiptuneSfx::menu_cursor: {
        f.resize(3u);
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz_q4 = 1047u * 16u; f[0].p1_duty = NesPulseDuty::duty_25; f[0].p1_vol = 11u;
        f[1].set_p1 = true; f[1].p1_on = true; f[1].p1_hz_q4 = 1568u * 16u; f[1].p1_duty = NesPulseDuty::duty_25; f[1].p1_vol = 9u;
        f[2].set_p1 = true; f[2].p1_on = true; f[2].p1_hz_q4 = 1568u * 16u; f[2].p1_duty = NesPulseDuty::duty_25; f[2].p1_vol = 4u;
        break;
    }
    case ClassicChiptuneSfx::menu_confirm: {
        f.resize(9u);
        static constexpr std::array<std::uint32_t, 4> kChime = {523u, 659u, 784u, 1047u};
        for (std::size_t i = 0u; i < 9u; ++i) {
            const std::uint32_t hz = kChime[std::min<std::size_t>(i / 2u, 3u)];
            const std::uint8_t vol = static_cast<std::uint8_t>(std::max<int>(2, 12 - static_cast<int>(i)));
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz_q4 = hz * 16u; f[i].p1_duty = NesPulseDuty::duty_50; f[i].p1_vol = vol;
            f[i].set_p2 = true; f[i].p2_on = true; f[i].p2_hz_q4 = (hz / 2u) * 16u; f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = static_cast<std::uint8_t>(vol / 2u);
        }
        break;
    }
    case ClassicChiptuneSfx::menu_cancel: {
        f.resize(7u);
        static constexpr std::array<std::uint32_t, 7> kDown = {440u, 392u, 330u, 294u, 262u, 220u, 196u};
        for (std::size_t i = 0u; i < 7u; ++i) {
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz_q4 = kDown[i] * 16u;
            f[i].p1_duty = NesPulseDuty::duty_25; f[i].p1_vol = static_cast<std::uint8_t>(11u - i);
        }
        break;
    }
    case ClassicChiptuneSfx::trophy_fanfare: {
        f.resize(28u);
        static constexpr std::array<std::uint32_t, 5> kFanfareP1 = {523u, 659u, 784u, 1047u, 1047u};
        static constexpr std::array<std::uint32_t, 5> kFanfareP2 = {392u, 523u, 659u, 784u, 784u};
        f[0].set_tri = true; f[0].tri_on = true; f[0].tri_hz_q4 = 131u * 16u;
        f[12].set_tri = true; f[12].tri_on = true; f[12].tri_hz_q4 = 196u * 16u;
        f[25].set_tri = true; f[25].tri_on = false;
        for (std::size_t i = 0u; i < 28u; ++i) {
            const std::size_t note = (i < 4u) ? 0u : (i < 8u) ? 1u : (i < 12u) ? 2u : (i < 20u) ? 3u : 4u;
            const std::uint8_t vol = (i < 18u)
                ? std::uint8_t{12u}
                : static_cast<std::uint8_t>(std::max<int>(1, 12 - static_cast<int>(i - 18u)));
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz_q4 = kFanfareP1[note] * 16u;
            f[i].p1_duty = NesPulseDuty::duty_50; f[i].p1_vol = vol;
            f[i].set_p2 = true; f[i].p2_on = true; f[i].p2_hz_q4 = kFanfareP2[note] * 16u;
            f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = static_cast<std::uint8_t>(std::max<int>(1, vol - 3));
        }
        break;
    }
    default:
        break;
    }
    return f;
}

} // namespace detail

// Pure deterministic integer/fixed-point 4-channel NES-style chiptune synthesizer.
// Renders interleaved stereo 16-bit PCM frames with zero external files and zero float math.
class ClassicProceduralChiptuneSynth {
public:
    static constexpr std::size_t kMaxSfxVoices = 6u;
    static constexpr std::int32_t kDuckFullQ12 = 4096;
    static constexpr std::int32_t kDefaultDuckTargetQ12 = 2662; // ~65% BGM gain (2662/4096)
    static constexpr std::uint32_t kDefaultDuckHoldFrames = 8u;
    static constexpr std::uint32_t kDefaultDuckReleaseFrames = 45u;

    explicit ClassicProceduralChiptuneSynth(std::uint32_t sample_rate = 44100u) {
        set_sample_rate(sample_rate);
    }

    void set_sample_rate(std::uint32_t sample_rate) {
        if (sample_rate != 44100u && sample_rate != 48000u) {
            throw std::invalid_argument("ClassicProceduralChiptuneSynth sample_rate must be 44100 or 48000 Hz");
        }
        if (sample_rate_ != sample_rate) {
            sample_rate_ = sample_rate;
            if (bgm_track_ != ClassicChiptuneBgmTrack::none) {
                recompute_bgm_timing();
            }
        }
    }

    std::uint32_t sample_rate() const noexcept { return sample_rate_; }

    void set_bgm_track(ClassicChiptuneBgmTrack track) {
        if (bgm_track_ == track) {
            return;
        }
        bgm_track_ = track;
        bgm_p1_.reset();
        bgm_p2_.reset();
        bgm_tri_.reset();
        bgm_noise_.reset();
        bgm_sample_cursor_ = 0u;
        bgm_loop_count_ = 0u;
        bgm_tick_accum_ = 0u;
        if (track == ClassicChiptuneBgmTrack::none) {
            bgm_seq_ = {};
            bgm_samples_per_step_ = 0u;
            bgm_intro_samples_ = 0u;
            bgm_total_samples_ = 0u;
            return;
        }
        bgm_seq_ = detail::build_chiptune_bgm_sequence(track);
        recompute_bgm_timing();
    }

    ClassicChiptuneBgmTrack current_bgm_track() const noexcept { return bgm_track_; }
    std::uint64_t bgm_loop_count() const noexcept { return bgm_loop_count_; }
    std::uint64_t bgm_sample_cursor() const noexcept { return bgm_sample_cursor_; }

    void trigger_sfx(ClassicChiptuneSfx sfx, std::int32_t pan_q8 = 0, std::uint16_t gain_q8 = 256u) {
        std::size_t target = kMaxSfxVoices;
        std::uint64_t oldest = ~std::uint64_t{0u};
        std::size_t oldest_idx = 0u;
        for (std::size_t i = 0u; i < kMaxSfxVoices; ++i) {
            if (!sfx_voices_[i].active) {
                target = i;
                break;
            }
            if (sfx_voices_[i].order < oldest) {
                oldest = sfx_voices_[i].order;
                oldest_idx = i;
            }
        }
        if (target == kMaxSfxVoices) {
            target = oldest_idx;
        }
        auto& v = sfx_voices_[target];
        v.reset();
        v.active = true;
        v.sfx = sfx;
        v.order = ++sfx_order_;
        v.frames = detail::build_chiptune_sfx_frames(sfx);
        v.samples_per_frame = static_cast<std::uint64_t>(sample_rate_ / 60u);
        v.total_samples = static_cast<std::uint64_t>(v.frames.size()) * v.samples_per_frame;
        const std::int32_t clamped_pan = std::clamp<std::int32_t>(pan_q8, -256, 256);
        v.pan_l_q8 = static_cast<std::int32_t>(clamped_pan > 0 ? (256 - clamped_pan) : 256);
        v.pan_r_q8 = static_cast<std::int32_t>(clamped_pan < 0 ? (256 + clamped_pan) : 256);
        v.gain_q8 = std::clamp<std::uint16_t>(gain_q8, 0u, 512u);
    }

    void stop_all_sfx() noexcept {
        for (auto& v : sfx_voices_) {
            v.reset();
        }
    }

    std::size_t active_sfx_count() const noexcept {
        std::size_t n = 0u;
        for (const auto& v : sfx_voices_) {
            if (v.active) {
                ++n;
            }
        }
        return n;
    }

    // Pure integer Q12 BGM gain ducking (~65% floor decaying smoothly back to 100% over ~45 frames).
    void trigger_bgm_duck(std::uint32_t release_frames = kDefaultDuckReleaseFrames,
                          std::int32_t target_q12 = kDefaultDuckTargetQ12,
                          std::uint32_t hold_frames = kDefaultDuckHoldFrames) noexcept {
        const std::uint64_t samples_per_frame = std::max<std::uint64_t>(1u, sample_rate_ / 60u);
        const std::int32_t clamped_target = std::clamp<std::int32_t>(target_q12, 512, kDuckFullQ12);
        bgm_duck_target_q12_ = std::min(bgm_duck_q12_, clamped_target);
        bgm_duck_q12_ = bgm_duck_target_q12_;
        bgm_duck_hold_samples_ =
            static_cast<std::uint64_t>(std::min<std::uint32_t>(hold_frames, 240u)) * samples_per_frame;
        bgm_duck_release_total_ =
            static_cast<std::uint64_t>(std::clamp<std::uint32_t>(release_frames, 1u, 600u)) * samples_per_frame;
        bgm_duck_release_pos_ = 0u;
    }

    std::int32_t current_bgm_duck_q12() const noexcept { return bgm_duck_q12_; }
    bool is_bgm_duck_active() const noexcept { return bgm_duck_q12_ < kDuckFullQ12; }

    void reset() noexcept {
        bgm_track_ = ClassicChiptuneBgmTrack::none;
        bgm_seq_ = {};
        bgm_p1_.reset();
        bgm_p2_.reset();
        bgm_tri_.reset();
        bgm_noise_.reset();
        bgm_sample_cursor_ = 0u;
        bgm_loop_count_ = 0u;
        bgm_tick_accum_ = 0u;
        bgm_duck_q12_ = kDuckFullQ12;
        bgm_duck_target_q12_ = kDefaultDuckTargetQ12;
        bgm_duck_hold_samples_ = 0u;
        bgm_duck_release_total_ = 0u;
        bgm_duck_release_pos_ = 0u;
        stop_all_sfx();
    }

    void render_frames(std::int16_t* interleaved_stereo_out,
                       std::size_t frame_count,
                       std::int32_t master_q12 = 4096,
                       std::int32_t bgm_q12 = 4096,
                       std::int32_t sfx_q12 = 4096) noexcept {
        if (frame_count == 0u || interleaved_stereo_out == nullptr) {
            return;
        }
        const std::int32_t eff_master = std::clamp<std::int32_t>(master_q12, 0, 4096);
        const std::int32_t eff_bgm = std::clamp<std::int32_t>(bgm_q12, 0, 4096);
        const std::int32_t eff_sfx = std::clamp<std::int32_t>(sfx_q12, 0, 4096);

        for (std::size_t i = 0u; i < frame_count; ++i) {
            const std::int32_t duck_q12 = step_bgm_duck_sample();
            std::int32_t bgm_l = 0;
            std::int32_t bgm_r = 0;
            step_bgm_sample(bgm_l, bgm_r);

            std::int32_t sfx_l = 0;
            std::int32_t sfx_r = 0;
            for (auto& v : sfx_voices_) {
                if (!v.active) {
                    continue;
                }
                std::int32_t vl = 0;
                std::int32_t vr = 0;
                v.step_sample(sample_rate_, vl, vr);
                sfx_l += vl;
                sfx_r += vr;
            }

            if (eff_master <= 0) {
                interleaved_stereo_out[i * 2u] = 0;
                interleaved_stereo_out[i * 2u + 1u] = 0;
                continue;
            }

            const std::int32_t ducked_bgm_q12 = static_cast<std::int32_t>(
                (static_cast<std::int64_t>(eff_bgm) * static_cast<std::int64_t>(duck_q12)) >> 12);
            const std::int64_t scaled_bgm_l = (static_cast<std::int64_t>(bgm_l) * ducked_bgm_q12 * 26) >> 12;
            const std::int64_t scaled_bgm_r = (static_cast<std::int64_t>(bgm_r) * ducked_bgm_q12 * 26) >> 12;
            const std::int64_t scaled_sfx_l = (static_cast<std::int64_t>(sfx_l) * eff_sfx * 32) >> 12;
            const std::int64_t scaled_sfx_r = (static_cast<std::int64_t>(sfx_r) * eff_sfx * 32) >> 12;

            const std::int32_t mix_l = static_cast<std::int32_t>(
                ((scaled_bgm_l + scaled_sfx_l) * eff_master) >> 12);
            const std::int32_t mix_r = static_cast<std::int32_t>(
                ((scaled_bgm_r + scaled_sfx_r) * eff_master) >> 12);

            interleaved_stereo_out[i * 2u] = detail::soft_limit_int16(mix_l);
            interleaved_stereo_out[i * 2u + 1u] = detail::soft_limit_int16(mix_r);
        }
    }

    std::vector<std::int16_t> render_frames(std::size_t frame_count,
                                            std::int32_t master_q12 = 4096,
                                            std::int32_t bgm_q12 = 4096,
                                            std::int32_t sfx_q12 = 4096) {
        std::vector<std::int16_t> out(frame_count * 2u, 0);
        if (frame_count > 0u) {
            render_frames(out.data(), frame_count, master_q12, bgm_q12, sfx_q12);
        }
        return out;
    }

private:
    struct SfxVoiceState {
        bool active = false;
        ClassicChiptuneSfx sfx = ClassicChiptuneSfx::kick_thump;
        std::uint64_t order = 0u;
        std::vector<detail::ChiptuneSfxFrame> frames{};
        std::uint64_t samples_per_frame = 735u;
        std::uint64_t total_samples = 0u;
        std::uint64_t sample_cursor = 0u;
        std::uint32_t tick_accum = 0u;
        std::int32_t pan_l_q8 = 256;
        std::int32_t pan_r_q8 = 256;
        std::uint16_t gain_q8 = 256u;
        detail::FixedPulseOsc p1{};
        detail::FixedPulseOsc p2{};
        detail::FixedTriangleOsc tri{};
        detail::FixedNoiseOsc noise{};

        void reset() noexcept {
            active = false;
            frames.clear();
            sample_cursor = 0u;
            total_samples = 0u;
            tick_accum = 0u;
            p1.reset();
            p2.reset();
            tri.reset();
            noise.reset();
        }

        void apply_frame(const detail::ChiptuneSfxFrame& f, std::uint32_t sr) noexcept {
            if (f.set_p1) {
                if (f.p1_on) {
                    p1.trigger(f.p1_hz_q4, f.p1_duty, f.p1_vol, f.p1_decay_q8, 0u, sr, f.p1_sweep_q4);
                } else {
                    p1.silence();
                }
            }
            if (f.set_p2) {
                if (f.p2_on) {
                    p2.trigger(f.p2_hz_q4, f.p2_duty, f.p2_vol, f.p2_decay_q8, 0u, sr, f.p2_sweep_q4);
                } else {
                    p2.silence();
                }
            }
            if (f.set_tri) {
                if (f.tri_on) {
                    tri.trigger(f.tri_hz_q4, sr, f.tri_sweep_q4);
                } else {
                    tri.silence();
                }
            }
            if (f.set_noise) {
                if (f.noise_on) {
                    noise.trigger(f.noise_period, f.noise_short, f.noise_vol, f.noise_decay_q8, 0u);
                } else {
                    noise.silence();
                }
            }
        }

        void step_sample(std::uint32_t sr, std::int32_t& out_l, std::int32_t& out_r) noexcept {
            if (!active || sample_cursor >= total_samples || samples_per_frame == 0u) {
                active = false;
                out_l = 0;
                out_r = 0;
                return;
            }
            if ((sample_cursor % samples_per_frame) == 0u) {
                const std::size_t idx = static_cast<std::size_t>(sample_cursor / samples_per_frame);
                if (idx < frames.size()) {
                    apply_frame(frames[idx], sr);
                }
            }
            tick_accum += 240u;
            if (tick_accum >= sr) {
                tick_accum -= sr;
                p1.tick_240hz(sr);
                p2.tick_240hz(sr);
                tri.tick_240hz(sr);
                noise.tick_240hz();
            }
            const std::int32_t s1 = p1.step();
            const std::int32_t s2 = p2.step();
            const std::int32_t s3 = tri.step();
            const std::int32_t s4 = noise.step(sr);
            const std::int32_t mono = s1 + s2 + s3 + s4;
            const std::int32_t scaled = (mono * static_cast<std::int32_t>(gain_q8)) >> 8;
            out_l = (scaled * pan_l_q8) >> 8;
            out_r = (scaled * pan_r_q8) >> 8;

            ++sample_cursor;
            if (sample_cursor >= total_samples) {
                active = false;
            }
        }
    };

    void recompute_bgm_timing() noexcept {
        const std::uint64_t unit = static_cast<std::uint64_t>(sample_rate_ / 300u);
        bgm_samples_per_step_ = unit * static_cast<std::uint64_t>(bgm_seq_.step_300ths);
        bgm_intro_samples_ = static_cast<std::uint64_t>(bgm_seq_.intro_steps.size()) * bgm_samples_per_step_;
        bgm_total_samples_ =
            (static_cast<std::uint64_t>(bgm_seq_.intro_steps.size()) +
             static_cast<std::uint64_t>(bgm_seq_.loop_steps.size())) * bgm_samples_per_step_;
    }

    void apply_bgm_pulse(detail::FixedPulseOsc& osc, const detail::ChiptuneBgmPulseNote& n) noexcept {
        if (n.note == detail::kChiptuneTie) {
            return;
        }
        if (n.note == detail::kChiptuneRest) {
            osc.silence();
            return;
        }
        const std::uint32_t hz_q4 = detail::chiptune_midi_to_hz_q4(n.note);
        osc.trigger(hz_q4, n.duty, n.vol, n.decay_q8, n.sustain, sample_rate_, 0, n.vibrato_q4);
    }

    void apply_bgm_noise(detail::ChiptuneNoiseDrum drum) noexcept {
        switch (drum) {
        case detail::ChiptuneNoiseDrum::hat_closed:
            bgm_noise_.trigger(2u, false, 6u, 320u, 0u);
            break;
        case detail::ChiptuneNoiseDrum::hat_open:
            bgm_noise_.trigger(3u, false, 7u, 110u, 0u);
            break;
        case detail::ChiptuneNoiseDrum::snare:
            bgm_noise_.trigger(7u, false, 11u, 220u, 0u);
            break;
        case detail::ChiptuneNoiseDrum::crash:
            bgm_noise_.trigger(5u, false, 11u, 85u, 0u);
            break;
        case detail::ChiptuneNoiseDrum::kick_noise:
            bgm_noise_.trigger(10u, false, 10u, 340u, 0u);
            break;
        case detail::ChiptuneNoiseDrum::rim_tick:
            bgm_noise_.trigger(1u, false, 4u, 360u, 0u);
            break;
        case detail::ChiptuneNoiseDrum::metal_buzz:
            bgm_noise_.trigger(4u, true, 8u, 240u, 0u);
            break;
        case detail::ChiptuneNoiseDrum::none:
        default:
            break;
        }
    }

    void apply_bgm_step(const detail::ChiptuneBgmStep& step) noexcept {
        apply_bgm_pulse(bgm_p1_, step.p1);
        apply_bgm_pulse(bgm_p2_, step.p2);
        if (step.tri_note == detail::kChiptuneRest) {
            bgm_tri_.silence();
        } else if (step.tri_note != detail::kChiptuneTie) {
            bgm_tri_.trigger(detail::chiptune_midi_to_hz_q4(step.tri_note), sample_rate_);
        }
        apply_bgm_noise(step.noise);
    }

    void step_bgm_sample(std::int32_t& out_l, std::int32_t& out_r) noexcept {
        if (bgm_track_ == ClassicChiptuneBgmTrack::none || bgm_total_samples_ == 0u || bgm_samples_per_step_ == 0u) {
            out_l = 0;
            out_r = 0;
            return;
        }
        if ((bgm_sample_cursor_ % bgm_samples_per_step_) == 0u) {
            if (bgm_sample_cursor_ < bgm_intro_samples_) {
                const std::size_t idx = static_cast<std::size_t>(bgm_sample_cursor_ / bgm_samples_per_step_);
                if (idx < bgm_seq_.intro_steps.size()) {
                    apply_bgm_step(bgm_seq_.intro_steps[idx]);
                }
            } else {
                const std::size_t idx = static_cast<std::size_t>(
                    (bgm_sample_cursor_ - bgm_intro_samples_) / bgm_samples_per_step_);
                if (idx < bgm_seq_.loop_steps.size()) {
                    apply_bgm_step(bgm_seq_.loop_steps[idx]);
                }
            }
        }
        bgm_tick_accum_ += 240u;
        if (bgm_tick_accum_ >= sample_rate_) {
            bgm_tick_accum_ -= sample_rate_;
            bgm_p1_.tick_240hz(sample_rate_);
            bgm_p2_.tick_240hz(sample_rate_);
            bgm_tri_.tick_240hz(sample_rate_);
            bgm_noise_.tick_240hz();
        }
        const std::int32_t p1 = bgm_p1_.step();
        const std::int32_t p2 = bgm_p2_.step();
        const std::int32_t tri = bgm_tri_.step();
        const std::int32_t noi = bgm_noise_.step(sample_rate_);

        // Subtle NES stereo width: Pulse 1 slightly left, Pulse 2 slightly right, Tri & Noise centered.
        out_l = (p1 * 7) / 6 + (p2 * 5) / 6 + tri + (noi * 5) / 6;
        out_r = (p1 * 5) / 6 + (p2 * 7) / 6 + tri + (noi * 5) / 6;

        ++bgm_sample_cursor_;
        if (bgm_sample_cursor_ >= bgm_total_samples_) {
            if (bgm_seq_.loop_steps.empty()) {
                bgm_sample_cursor_ = bgm_intro_samples_;
            } else {
                bgm_sample_cursor_ = bgm_intro_samples_;
            }
            ++bgm_loop_count_;
        }
    }

    std::uint32_t sample_rate_ = 44100u;
    ClassicChiptuneBgmTrack bgm_track_ = ClassicChiptuneBgmTrack::none;
    detail::ChiptuneBgmSequence bgm_seq_{};
    detail::FixedPulseOsc bgm_p1_{};
    detail::FixedPulseOsc bgm_p2_{};
    detail::FixedTriangleOsc bgm_tri_{};
    detail::FixedNoiseOsc bgm_noise_{};
    std::uint64_t bgm_samples_per_step_ = 0u;
    std::uint64_t bgm_intro_samples_ = 0u;
    std::uint64_t bgm_total_samples_ = 0u;
    std::uint64_t bgm_sample_cursor_ = 0u;
    std::uint64_t bgm_loop_count_ = 0u;
    std::uint32_t bgm_tick_accum_ = 0u;

    std::int32_t step_bgm_duck_sample() noexcept {
        if (bgm_duck_hold_samples_ > 0u) {
            --bgm_duck_hold_samples_;
            bgm_duck_q12_ = bgm_duck_target_q12_;
            return bgm_duck_q12_;
        }
        if (bgm_duck_release_pos_ < bgm_duck_release_total_) {
            ++bgm_duck_release_pos_;
            const std::int64_t span = static_cast<std::int64_t>(kDuckFullQ12 - bgm_duck_target_q12_);
            const std::int64_t delta =
                (span * static_cast<std::int64_t>(bgm_duck_release_pos_)) /
                static_cast<std::int64_t>(bgm_duck_release_total_);
            bgm_duck_q12_ = std::clamp<std::int32_t>(
                bgm_duck_target_q12_ + static_cast<std::int32_t>(delta),
                bgm_duck_target_q12_,
                kDuckFullQ12);
            return bgm_duck_q12_;
        }
        bgm_duck_q12_ = kDuckFullQ12;
        return bgm_duck_q12_;
    }

    std::array<SfxVoiceState, kMaxSfxVoices> sfx_voices_{};
    std::uint64_t sfx_order_ = 0u;
    std::int32_t bgm_duck_q12_ = kDuckFullQ12;
    std::int32_t bgm_duck_target_q12_ = kDefaultDuckTargetQ12;
    std::uint64_t bgm_duck_hold_samples_ = 0u;
    std::uint64_t bgm_duck_release_total_ = 0u;
    std::uint64_t bgm_duck_release_pos_ = 0u;
};

// Coordinates procedural 4-channel NES chiptune synthesis with ClassicAudioMixer
// WAV pack overrides (--audio-pack / --mod-pack), volume sliders, mute, and --no-audio.
class ClassicHostAudioEngine {
public:
    void reset() noexcept {
        synth_.reset();
        last_phase_.reset();
        last_pass_sequence_.reset();
        last_home_goals_.reset();
        last_away_goals_.reset();
        was_shot_flight_ = false;
        was_special_choosing_ = false;
        was_boss_overdrive_ = false;
        was_story_active_ = false;
        last_cutin_sfx_seq_.reset();
        last_flow_stage_.reset();
        last_whistle_short_seq_.reset();
        last_whistle_long_seq_.reset();
        last_pk_stage_.reset();
        last_pk_home_goals_.reset();
        last_pk_away_goals_.reset();
        last_restart_caller_.reset();
    }

    ClassicProceduralChiptuneSynth& synth() noexcept { return synth_; }
    const ClassicProceduralChiptuneSynth& synth() const noexcept { return synth_; }

    void trigger_bgm_duck(std::uint32_t release_frames = ClassicProceduralChiptuneSynth::kDefaultDuckReleaseFrames,
                          std::int32_t target_q12 = ClassicProceduralChiptuneSynth::kDefaultDuckTargetQ12,
                          std::uint32_t hold_frames = ClassicProceduralChiptuneSynth::kDefaultDuckHoldFrames) noexcept {
        synth_.trigger_bgm_duck(release_frames, target_q12, hold_frames);
    }

    std::int32_t current_bgm_duck_q12() const noexcept { return synth_.current_bgm_duck_q12(); }
    int current_bgm_duck_pct() const noexcept {
        return std::clamp(static_cast<int>((current_bgm_duck_q12() * 100 + 2048) / 4096), 0, 100);
    }
    bool is_bgm_duck_active() const noexcept { return synth_.is_bgm_duck_active(); }

    static void toggle_mute_with_feedback(ClassicAudioMixer& mixer,
                                          ClassicHostAudioEngine& host_audio) {
        const bool next_muted = !mixer.is_muted();
        mixer.set_muted(next_muted);
        if (next_muted) {
            host_audio.synth().stop_all_sfx();
        } else {
            host_audio.play_sfx(ClassicChiptuneSfx::menu_cursor, mixer);
        }
    }

    void play_test_chime_chiptune_fallback(ClassicAudioMixer& mixer) {
        if (mixer.is_headless_silent() || mixer.is_muted()) {
            return;
        }
        if (!mixer.has_override(ClassicAudioCue::menu_confirm)) {
            synth_.trigger_sfx(ClassicChiptuneSfx::menu_confirm, 0, 256u);
        }
        if (!mixer.has_override(ClassicAudioCue::referee_whistle_short)) {
            synth_.trigger_bgm_duck(32u, 2662, 8u);
            synth_.trigger_sfx(ClassicChiptuneSfx::whistle_short, 0, 180u);
        }
    }

    void notify_story_voice_dub(ClassicAudioMixer& mixer, bool play_blip = false) {
        synth_.trigger_bgm_duck(45u, 2662, 12u);
        if (play_blip && mixer.has_override(ClassicAudioCue::text_typewriter_blip)) {
            mixer.play_sfx(ClassicAudioCue::text_typewriter_blip, false);
        }
    }

    static ClassicChiptuneBgmTrack select_bgm_track(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        bool story_active,
        bool boss_overdrive_active,
        bool allow_boss_overdrive) noexcept {
        const auto& session = state.session;
        if (flow.stage == ClassicMatchFlowStage::finished ||
            session.phase == FieldSessionPhase::match_result_pending) {
            const bool winning = !session.score || session.score->left_goals >= session.score->right_goals;
            return winning ? ClassicChiptuneBgmTrack::victory : ClassicChiptuneBgmTrack::defeat;
        }
        if (session.phase == FieldSessionPhase::goal_celebration_pending) {
            return ClassicChiptuneBgmTrack::victory;
        }
        if (allow_boss_overdrive && boss_overdrive_active) {
            return ClassicChiptuneBgmTrack::boss_overdrive;
        }
        if (flow.stage == ClassicMatchFlowStage::penalties ||
            session.original_penalty.has_value() ||
            flow.period == ClassicMatchPeriod::extra_first_half ||
            flow.period == ClassicMatchPeriod::extra_second_half) {
            return ClassicChiptuneBgmTrack::et_pk;
        }
        if (story_active ||
            flow.stage == ClassicMatchFlowStage::interval ||
            session.phase == FieldSessionPhase::restart_tactics ||
            session.phase == FieldSessionPhase::period_end ||
            (session.phase >= FieldSessionPhase::observed_period_display &&
             session.phase <= FieldSessionPhase::observed_interval_restart)) {
            return ClassicChiptuneBgmTrack::halftime;
        }
        const std::uint8_t p_raw = (session.lifecycle && session.lifecycle->period27)
            ? *session.lifecycle->period27
            : static_cast<std::uint8_t>(flow.period);
        const bool is_second_half = (p_raw >= 1u) ||
            (flow.period == ClassicMatchPeriod::second_half);
        const std::uint16_t rem = session.current.clock.remaining;
        const bool urgent_clock = (rem > 0u && rem <= 30u);
        if (is_second_half || urgent_clock) {
            return ClassicChiptuneBgmTrack::second_half;
        }
        return ClassicChiptuneBgmTrack::play_first_half;
    }

    void play_sfx(ClassicChiptuneSfx sfx,
                  ClassicAudioMixer& mixer,
                  float pan = 0.0f,
                  float gain_scale = 1.0f) {
        if (mixer.is_headless_silent() || mixer.is_muted()) {
            return;
        }
        switch (sfx) {
        case ClassicChiptuneSfx::trophy_fanfare:
        case ClassicChiptuneSfx::crowd_roar_swell:
        case ClassicChiptuneSfx::net_swish:
        case ClassicChiptuneSfx::special_shot_charge:
            synth_.trigger_bgm_duck(45u, ClassicProceduralChiptuneSynth::kDefaultDuckTargetQ12, 10u);
            break;
        case ClassicChiptuneSfx::whistle_short:
        case ClassicChiptuneSfx::whistle_long:
            synth_.trigger_bgm_duck(32u, 2662, 8u);
            break;
        case ClassicChiptuneSfx::tackle_clash:
        case ClassicChiptuneSfx::post_clang:
        case ClassicChiptuneSfx::keeper_catch_thud:
        case ClassicChiptuneSfx::keeper_dive_whoosh:
            synth_.trigger_bgm_duck(22u, 3072, 5u);
            break;
        default:
            break;
        }
        if (const auto mapped = classic_audio_cue_for_chiptune_sfx(sfx)) {
            if (mixer.has_override(*mapped)) {
                mixer.play_sfx(*mapped, std::clamp(pan, -1.0f, 1.0f), std::clamp(gain_scale, 0.0f, 2.0f));
                return;
            }
        }
        const std::int32_t pan_q8 = static_cast<std::int32_t>(
            std::lround(std::clamp(pan, -1.0f, 1.0f) * 256.0f));
        const std::uint16_t gain_q8 = static_cast<std::uint16_t>(
            std::lround(std::clamp(gain_scale, 0.0f, 2.0f) * 256.0f));
        synth_.trigger_sfx(sfx, pan_q8, gain_q8);
    }

    void mark_cutin_sfx_sequence(std::uint64_t seq) noexcept {
        last_cutin_sfx_seq_ = seq;
    }

    ClassicChiptuneBgmTrack sync_match_audio(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        bool story_active,
        const std::optional<PassOutcome>& pass_outcome,
        bool boss_overdrive_active,
        bool allow_boss_overdrive,
        ClassicAudioMixer& mixer) {
        synth_.set_sample_rate(mixer.sample_rate());
        const auto track = select_bgm_track(
            state, flow, story_active, boss_overdrive_active, allow_boss_overdrive);
        const auto mapped_bgm = classic_audio_cue_for_chiptune_bgm(
            track, state.session.current.field.side, story_active);

        if (mapped_bgm && mixer.has_override(*mapped_bgm)) {
            synth_.set_bgm_track(ClassicChiptuneBgmTrack::none);
            if (mixer.current_bgm() != *mapped_bgm) {
                mixer.play_bgm(*mapped_bgm, 250u);
            }
        } else {
            if (mixer.current_bgm().has_value()) {
                mixer.stop_bgm(0u);
            }
            synth_.set_bgm_track(track);
        }

        const bool overdrive_now = allow_boss_overdrive && boss_overdrive_active;
        if (overdrive_now && !was_boss_overdrive_) {
            play_sfx(ClassicChiptuneSfx::special_shot_charge, mixer, 0.0f, 0.9f);
        }
        was_boss_overdrive_ = overdrive_now;

        if (story_active && !was_story_active_) {
            synth_.trigger_bgm_duck(45u, 2662, 12u);
        }
        was_story_active_ = story_active;

        const bool cutin_handled_seq = last_cutin_sfx_seq_.has_value() &&
            *last_cutin_sfx_seq_ == state.last_sequence;

        if (state.session.score) {
            const auto hg = state.session.score->left_goals;
            const auto ag = state.session.score->right_goals;
            if ((last_home_goals_ && hg > *last_home_goals_) ||
                (last_away_goals_ && ag > *last_away_goals_)) {
                if (!cutin_handled_seq) {
                    play_sfx(ClassicChiptuneSfx::net_swish, mixer, 0.0f, 0.9f);
                    play_sfx(ClassicChiptuneSfx::crowd_roar_swell, mixer, 0.0f, 1.0f);
                }
            }
            last_home_goals_ = hg;
            last_away_goals_ = ag;
        }

        const bool in_shot_flight = state.session.shot_flight.has_value();
        if (in_shot_flight && !was_shot_flight_ && !cutin_handled_seq) {
            play_sfx(ClassicChiptuneSfx::kick_thump, mixer);
        }
        was_shot_flight_ = in_shot_flight;

        const bool in_special_choosing = state.session.special_move_context &&
            state.session.special_move_context->menu &&
            state.session.special_move_context->menu->stage == SpecialMoveMenuStage::choosing;
        if (in_special_choosing && !was_special_choosing_) {
            play_sfx(ClassicChiptuneSfx::special_shot_charge, mixer);
        } else if (!in_special_choosing && was_special_choosing_ &&
                   state.session.special_move_context.has_value() && !cutin_handled_seq) {
            play_sfx(ClassicChiptuneSfx::kick_thump, mixer, 0.0f, 1.1f);
            if (mixer.has_override(ClassicAudioCue::special_shot_roar)) {
                mixer.play_sfx(ClassicAudioCue::special_shot_roar, 0.0f, 0.95f);
            }
        }
        was_special_choosing_ = in_special_choosing;

        auto trigger_short_whistle = [&]() {
            if (!last_whistle_short_seq_ || *last_whistle_short_seq_ != state.last_sequence) {
                last_whistle_short_seq_ = state.last_sequence;
                play_sfx(ClassicChiptuneSfx::whistle_short, mixer);
            }
        };
        auto trigger_long_whistle = [&]() {
            if (!last_whistle_long_seq_ || *last_whistle_long_seq_ != state.last_sequence) {
                last_whistle_long_seq_ = state.last_sequence;
                play_sfx(ClassicChiptuneSfx::whistle_long, mixer);
            }
        };

        if (last_flow_stage_ != flow.stage) {
            const auto prev_flow = last_flow_stage_;
            last_flow_stage_ = flow.stage;
            if (prev_flow.has_value() && *prev_flow == ClassicMatchFlowStage::interval &&
                (flow.stage == ClassicMatchFlowStage::playing ||
                 flow.stage == ClassicMatchFlowStage::penalties)) {
                trigger_short_whistle();
            } else if ((flow.stage == ClassicMatchFlowStage::interval ||
                        flow.stage == ClassicMatchFlowStage::finished) &&
                       prev_flow.has_value()) {
                trigger_long_whistle();
                if (flow.stage == ClassicMatchFlowStage::finished &&
                    (!state.session.score ||
                     state.session.score->left_goals >= state.session.score->right_goals)) {
                    play_sfx(ClassicChiptuneSfx::trophy_fanfare, mixer, 0.0f, 0.9f);
                }
            }
        }

        if (state.session.original_penalty) {
            const auto& pk = *state.session.original_penalty;
            const std::uint8_t pk_h = pk.goals610[0];
            const std::uint8_t pk_a = pk.goals610[1];
            const bool pk_goal_scored =
                (last_pk_home_goals_ && pk_h > *last_pk_home_goals_) ||
                (last_pk_away_goals_ && pk_a > *last_pk_away_goals_);
            if (last_pk_stage_ != pk.stage) {
                last_pk_stage_ = pk.stage;
                switch (pk.stage) {
                case ClassicOriginalPenaltyStage::order_entry:
                case ClassicOriginalPenaltyStage::opening_presentation:
                case ClassicOriginalPenaltyStage::sudden_death_presentation:
                    trigger_short_whistle();
                    break;
                case ClassicOriginalPenaltyStage::kicker_presentation:
                    if (!cutin_handled_seq) {
                        play_sfx(ClassicChiptuneSfx::special_shot_charge, mixer, 0.0f, 0.55f);
                    }
                    break;
                case ClassicOriginalPenaltyStage::result_presentation:
                case ClassicOriginalPenaltyStage::credit_result:
                    if (!cutin_handled_seq) {
                        if (pk_goal_scored) {
                            play_sfx(ClassicChiptuneSfx::net_swish, mixer, 0.0f, 0.9f);
                            play_sfx(ClassicChiptuneSfx::crowd_roar_swell, mixer, 0.0f, 1.0f);
                        } else {
                            play_sfx(ClassicChiptuneSfx::keeper_dive_whoosh, mixer, 0.0f, 0.85f);
                            play_sfx(ClassicChiptuneSfx::post_clang, mixer, 0.0f, 0.7f);
                        }
                    }
                    break;
                case ClassicOriginalPenaltyStage::final_presentation:
                case ClassicOriginalPenaltyStage::complete:
                    trigger_long_whistle();
                    if (pk_h >= pk_a) {
                        play_sfx(ClassicChiptuneSfx::trophy_fanfare, mixer, 0.0f, 0.9f);
                    }
                    break;
                default:
                    break;
                }
            } else if (pk_goal_scored && !cutin_handled_seq) {
                play_sfx(ClassicChiptuneSfx::net_swish, mixer, 0.0f, 0.9f);
                play_sfx(ClassicChiptuneSfx::crowd_roar_swell, mixer, 0.0f, 1.0f);
            }
            last_pk_home_goals_ = pk_h;
            last_pk_away_goals_ = pk_a;
        } else {
            last_pk_stage_.reset();
            last_pk_home_goals_.reset();
            last_pk_away_goals_.reset();
        }

        if (state.session.boundary_restart) {
            const auto caller = state.session.boundary_restart->caller;
            if (!last_restart_caller_ || *last_restart_caller_ != caller) {
                last_restart_caller_ = caller;
                trigger_short_whistle();
            }
        } else {
            last_restart_caller_.reset();
        }

        if (last_phase_ != state.session.phase) {
            last_phase_ = state.session.phase;
            switch (state.session.phase) {
            case FieldSessionPhase::goal_celebration_pending:
            case FieldSessionPhase::area_action4_keeper_result0_goal:
            case FieldSessionPhase::sampled_opponent_goal_scored:
            case FieldSessionPhase::sampled_player19_return_goal_scored:
            case FieldSessionPhase::sampled_score24_goal_scored:
            case FieldSessionPhase::ordinary_return_goal_area_goal_scored:
            case FieldSessionPhase::player3_area_goal_scored:
                if (!cutin_handled_seq) {
                    play_sfx(ClassicChiptuneSfx::net_swish, mixer, 0.0f, 0.9f);
                    play_sfx(ClassicChiptuneSfx::crowd_roar_swell, mixer, 0.0f, 1.0f);
                }
                break;
            case FieldSessionPhase::period_end:
            case FieldSessionPhase::observed_period_display:
            case FieldSessionPhase::observed_interval_stamina:
            case FieldSessionPhase::match_result_pending:
                trigger_long_whistle();
                if (state.session.phase == FieldSessionPhase::match_result_pending &&
                    (!state.session.score ||
                     state.session.score->left_goals >= state.session.score->right_goals)) {
                    play_sfx(ClassicChiptuneSfx::trophy_fanfare, mixer, 0.0f, 0.85f);
                }
                break;
            case FieldSessionPhase::goal_kickoff_pending:
            case FieldSessionPhase::restart_action_poll:
            case FieldSessionPhase::penalty_shootout_pending:
            case FieldSessionPhase::player21_corner_setup:
            case FieldSessionPhase::restart_foul_attack_pending:
            case FieldSessionPhase::restart_goal_foul_choice:
            case FieldSessionPhase::restart_position_ready:
                trigger_short_whistle();
                break;
            case FieldSessionPhase::restart_flight_setup:
            case FieldSessionPhase::restart_delivery_presentation:
            case FieldSessionPhase::player21_corner_clocked:
                if (!in_shot_flight && !cutin_handled_seq) {
                    play_sfx(ClassicChiptuneSfx::kick_thump, mixer, 0.0f, 0.85f);
                }
                break;
            case FieldSessionPhase::field_contact_prepared:
            case FieldSessionPhase::field_contact_compared:
            case FieldSessionPhase::restart_contact_prepared:
                if (!cutin_handled_seq) {
                    play_sfx(ClassicChiptuneSfx::tackle_clash, mixer, 0.0f, 0.9f);
                }
                break;
            case FieldSessionPhase::route1_shot_presentation_pending:
                if (!in_shot_flight && !cutin_handled_seq) {
                    play_sfx(ClassicChiptuneSfx::kick_thump, mixer, 0.0f, 0.95f);
                }
                break;
            case FieldSessionPhase::keeper_possession:
            case FieldSessionPhase::direct_keeper_possession:
                play_sfx(ClassicChiptuneSfx::keeper_catch_thud, mixer);
                break;
            case FieldSessionPhase::keeper_punch_recovery:
                if (mixer.has_override(ClassicAudioCue::keeper_punch)) {
                    mixer.play_sfx(ClassicAudioCue::keeper_punch, 0.0f, 1.0f);
                } else {
                    play_sfx(ClassicChiptuneSfx::keeper_dive_whoosh, mixer);
                }
                break;
            case FieldSessionPhase::stunned_keeper_decided:
            case FieldSessionPhase::shot_loose_recovery:
            case FieldSessionPhase::restart_shot_loose_entry:
                if (!cutin_handled_seq) {
                    play_sfx(ClassicChiptuneSfx::post_clang, mixer, 0.0f, 0.9f);
                }
                break;
            case FieldSessionPhase::keeper_presentation_pending:
            case FieldSessionPhase::direct_keeper_result_pending:
                if (!cutin_handled_seq) {
                    play_sfx(ClassicChiptuneSfx::keeper_dive_whoosh, mixer, 0.0f, 0.85f);
                }
                break;
            default:
                break;
            }
        }

        if (pass_outcome && last_pass_sequence_ != state.last_sequence) {
            last_pass_sequence_ = state.last_sequence;
            play_sfx(pass_outcome->kind == PassOutcomeKind::intercepted
                ? ClassicChiptuneSfx::tackle_clash
                : ClassicChiptuneSfx::pass_blip,
                mixer);
        }
        return track;
    }

    void render_frames(ClassicAudioMixer& mixer,
                       std::int16_t* interleaved_stereo_out,
                       std::size_t frame_count) {
        if (frame_count == 0u) {
            return;
        }
        if (interleaved_stereo_out == nullptr) {
            throw std::invalid_argument("ClassicHostAudioEngine::render_frames requires non-null output buffer");
        }
        if (mixer.is_headless_silent() || mixer.is_muted() || mixer.master_volume() <= 0.0f) {
            std::fill_n(interleaved_stereo_out, frame_count * 2u, std::int16_t{0});
            return;
        }

        synth_.set_sample_rate(mixer.sample_rate());
        const std::int32_t master_q12 = static_cast<std::int32_t>(
            std::lround(std::clamp(mixer.master_volume(), 0.0f, 1.0f) * 4096.0f));
        const std::int32_t bgm_q12 = static_cast<std::int32_t>(
            std::lround(std::clamp(mixer.bgm_volume(), 0.0f, 1.0f) * 4096.0f));
        const std::int32_t sfx_q12 = static_cast<std::int32_t>(
            std::lround(std::clamp(mixer.sfx_volume(), 0.0f, 1.0f) * 4096.0f));

        const std::int32_t pre_duck_q12 = synth_.current_bgm_duck_q12();
        synth_.render_frames(interleaved_stereo_out, frame_count, master_q12, bgm_q12, sfx_q12);
        const std::int32_t post_duck_q12 = synth_.current_bgm_duck_q12();

        const bool mixer_has_audio =
            (mixer.current_bgm().has_value() && bgm_q12 > 0) ||
            (mixer.active_sfx_count() > 0u && sfx_q12 > 0);
        if (mixer_has_audio) {
            mixer_scratch_.resize(frame_count * 2u);
            mixer.render_frames(mixer_scratch_.data(), frame_count);
            const bool duck_mixer_bgm_only =
                mixer.current_bgm().has_value() &&
                mixer.active_sfx_count() == 0u &&
                pre_duck_q12 < ClassicProceduralChiptuneSynth::kDuckFullQ12;
            const std::int32_t block_duck_q12 = static_cast<std::int32_t>(
                (static_cast<std::int64_t>(pre_duck_q12) + static_cast<std::int64_t>(post_duck_q12)) / 2);
            for (std::size_t i = 0u; i < frame_count * 2u; ++i) {
                std::int32_t msample = static_cast<std::int32_t>(mixer_scratch_[i]);
                if (duck_mixer_bgm_only) {
                    msample = static_cast<std::int32_t>(
                        (static_cast<std::int64_t>(msample) * static_cast<std::int64_t>(block_duck_q12)) >> 12);
                }
                const std::int32_t sum =
                    static_cast<std::int32_t>(interleaved_stereo_out[i]) + msample;
                interleaved_stereo_out[i] = detail::soft_limit_int16(sum);
            }
        }
    }

    std::vector<std::int16_t> render_frames(ClassicAudioMixer& mixer, std::size_t frame_count) {
        std::vector<std::int16_t> out(frame_count * 2u, 0);
        if (frame_count > 0u) {
            render_frames(mixer, out.data(), frame_count);
        }
        return out;
    }

private:
    ClassicProceduralChiptuneSynth synth_{};
    std::vector<std::int16_t> mixer_scratch_{};
    std::optional<FieldSessionPhase> last_phase_{};
    std::optional<std::uint64_t> last_pass_sequence_{};
    std::optional<std::uint8_t> last_home_goals_{};
    std::optional<std::uint8_t> last_away_goals_{};
    std::optional<std::uint64_t> last_cutin_sfx_seq_{};
    std::optional<ClassicMatchFlowStage> last_flow_stage_{};
    std::optional<std::uint64_t> last_whistle_short_seq_{};
    std::optional<std::uint64_t> last_whistle_long_seq_{};
    std::optional<ClassicOriginalPenaltyStage> last_pk_stage_{};
    std::optional<std::uint8_t> last_pk_home_goals_{};
    std::optional<std::uint8_t> last_pk_away_goals_{};
    std::optional<BoundaryRestartCaller> last_restart_caller_{};
    bool was_shot_flight_ = false;
    bool was_special_choosing_ = false;
    bool was_boss_overdrive_ = false;
    bool was_story_active_ = false;
};

// Routes Classic state transitions & pass outcomes to ClassicAudioMixer BGM/SFX cues.
class ClassicAudioEventRouter {
public:
    void reset() noexcept {
        last_phase_.reset();
        last_pass_sequence_.reset();
        last_home_goals_.reset();
        last_away_goals_.reset();
        was_shot_flight_ = false;
        was_special_choosing_ = false;
    }

    static void play_menu_cursor(ClassicAudioMixer& mixer) {
        mixer.play_sfx(ClassicAudioCue::menu_cursor, false);
    }

    static void play_menu_confirm(ClassicAudioMixer& mixer) {
        mixer.play_sfx(ClassicAudioCue::menu_confirm, false);
    }

    static void play_menu_cancel(ClassicAudioMixer& mixer) {
        mixer.play_sfx(ClassicAudioCue::menu_cancel, false);
    }

    static void play_menu_cursor(ClassicAudioMixer& mixer, ClassicHostAudioEngine* host_audio) {
        if (host_audio) {
            host_audio->play_sfx(ClassicChiptuneSfx::menu_cursor, mixer);
        } else {
            play_menu_cursor(mixer);
        }
    }

    static void play_menu_confirm(ClassicAudioMixer& mixer, ClassicHostAudioEngine* host_audio) {
        if (host_audio) {
            host_audio->play_sfx(ClassicChiptuneSfx::menu_confirm, mixer);
        } else {
            play_menu_confirm(mixer);
        }
    }

    static void play_menu_cancel(ClassicAudioMixer& mixer, ClassicHostAudioEngine* host_audio) {
        if (host_audio) {
            host_audio->play_sfx(ClassicChiptuneSfx::menu_cancel, mixer);
        } else {
            play_menu_cancel(mixer);
        }
    }

    static void play_test_chime(ClassicAudioMixer& mixer, ClassicHostAudioEngine* host_audio = nullptr) {
        if (host_audio) {
            host_audio->play_sfx(ClassicChiptuneSfx::menu_confirm, mixer);
            host_audio->play_sfx(ClassicChiptuneSfx::whistle_short, mixer, 0.0f, 0.7f);
            return;
        }
        mixer.play_sfx(ClassicAudioCue::menu_confirm);
        mixer.play_sfx(ClassicAudioCue::referee_whistle_short, 0.0f, 0.7f);
    }

    static void play_whistle_kickoff(ClassicAudioMixer& mixer, ClassicHostAudioEngine* host_audio = nullptr) {
        if (host_audio) {
            host_audio->play_sfx(ClassicChiptuneSfx::whistle_short, mixer);
        } else {
            mixer.play_sfx(ClassicAudioCue::referee_whistle_short, false);
        }
    }

    static void play_whistle_halftime(ClassicAudioMixer& mixer, ClassicHostAudioEngine* host_audio = nullptr) {
        if (host_audio) {
            host_audio->play_sfx(ClassicChiptuneSfx::whistle_long, mixer);
        } else {
            mixer.play_sfx(ClassicAudioCue::referee_whistle_long, false);
        }
    }

    enum class DuelBeatCueKind : std::uint8_t {
        none = 0,
        shot_windup = 1,
        ball_flight_streak = 2,
        defender_clash = 3,
        keeper_duel = 4,
        stunned_keeper = 5,
        shot_approach = 6,
        keeper_outlet = 7,
        goal_celebration = 8
    };

    static std::optional<ClassicAudioCue> select_duel_cutin_sfx(
        DuelBeatCueKind kind,
        bool is_special_move = false) noexcept {
        switch (kind) {
        case DuelBeatCueKind::shot_windup:
            return is_special_move ? ClassicAudioCue::special_shot_charge : ClassicAudioCue::ball_kick_shot;
        case DuelBeatCueKind::ball_flight_streak:
            return ClassicAudioCue::ball_kick_shot;
        case DuelBeatCueKind::defender_clash:
            return ClassicAudioCue::tackle_impact;
        case DuelBeatCueKind::keeper_duel:
            return ClassicAudioCue::special_shot_charge;
        case DuelBeatCueKind::stunned_keeper:
            return ClassicAudioCue::player_blow_away;
        case DuelBeatCueKind::shot_approach:
            return ClassicAudioCue::special_shot_roar;
        case DuelBeatCueKind::keeper_outlet:
            return ClassicAudioCue::keeper_catch;
        case DuelBeatCueKind::goal_celebration:
            return ClassicAudioCue::crowd_goal_cheer;
        case DuelBeatCueKind::none:
        default:
            return std::nullopt;
        }
    }

    static std::optional<ClassicChiptuneSfx> select_duel_cutin_chiptune_sfx(
        DuelBeatCueKind kind,
        bool is_special_move = false) noexcept {
        switch (kind) {
        case DuelBeatCueKind::shot_windup:
            return is_special_move ? ClassicChiptuneSfx::special_shot_charge : ClassicChiptuneSfx::kick_thump;
        case DuelBeatCueKind::ball_flight_streak:
            return ClassicChiptuneSfx::kick_thump;
        case DuelBeatCueKind::defender_clash:
            return ClassicChiptuneSfx::tackle_clash;
        case DuelBeatCueKind::keeper_duel:
            return ClassicChiptuneSfx::keeper_dive_whoosh;
        case DuelBeatCueKind::stunned_keeper:
            return ClassicChiptuneSfx::post_clang;
        case DuelBeatCueKind::shot_approach:
            return ClassicChiptuneSfx::special_shot_charge;
        case DuelBeatCueKind::keeper_outlet:
            return ClassicChiptuneSfx::keeper_catch_thud;
        case DuelBeatCueKind::goal_celebration:
            return ClassicChiptuneSfx::crowd_roar_swell;
        case DuelBeatCueKind::none:
        default:
            return std::nullopt;
        }
    }

    static void play_duel_cutin_cue(DuelBeatCueKind kind,
                                    ClassicAudioMixer& mixer,
                                    bool is_special_move = false,
                                    float pan = 0.0f,
                                    ClassicHostAudioEngine* host_audio = nullptr) {
        if (host_audio) {
            if (kind != DuelBeatCueKind::none) {
                host_audio->trigger_bgm_duck(45u, 2662, 8u);
            }
            if (kind == DuelBeatCueKind::goal_celebration) {
                host_audio->play_sfx(ClassicChiptuneSfx::net_swish, mixer, pan, 0.9f);
                host_audio->play_sfx(ClassicChiptuneSfx::crowd_roar_swell, mixer, pan, 0.95f);
                return;
            }
            if (kind == DuelBeatCueKind::stunned_keeper) {
                host_audio->play_sfx(ClassicChiptuneSfx::post_clang, mixer, pan, 0.85f);
                host_audio->play_sfx(ClassicChiptuneSfx::tackle_clash, mixer, pan, 0.7f);
                return;
            }
            if (const auto sfx = select_duel_cutin_chiptune_sfx(kind, is_special_move)) {
                host_audio->play_sfx(*sfx, mixer, pan, 0.9f);
            }
            return;
        }
        if (const auto cue = select_duel_cutin_sfx(kind, is_special_move)) {
            mixer.play_sfx(*cue, pan, 0.85f);
        }
    }

    static ClassicAudioCue select_bgm(const PhaseSessionState& session) noexcept {
        if (session.phase == FieldSessionPhase::match_result_pending) {
            const bool winning = !session.score || session.score->left_goals >= session.score->right_goals;
            return winning ? ClassicAudioCue::victory_result_bgm : ClassicAudioCue::defeat_result_bgm;
        }
        if (session.original_penalty.has_value()) {
            return ClassicAudioCue::penalty_shootout_bgm;
        }
        if (session.phase == FieldSessionPhase::restart_tactics ||
            session.phase == FieldSessionPhase::period_end ||
            (session.phase >= FieldSessionPhase::observed_period_display &&
             session.phase <= FieldSessionPhase::observed_interval_restart)) {
            return ClassicAudioCue::halftime_tactics_bgm;
        }
        if (session.special_move_context.has_value() ||
            session.phase == FieldSessionPhase::keeper_presentation_pending) {
            return ClassicAudioCue::special_duel_bgm;
        }
        return session.current.field.side == 0u
            ? ClassicAudioCue::home_possession_bgm
            : ClassicAudioCue::away_possession_bgm;
    }

    void observe(const MatchRuntimeState& state,
                 const std::optional<PassOutcome>& pass_outcome,
                 ClassicAudioMixer& mixer) {
        const auto bgm = select_bgm(state.session);
        if (mixer.current_bgm() != bgm) {
            mixer.play_bgm(bgm, 250u);
        }
        if (state.session.score) {
            const auto hg = state.session.score->left_goals;
            const auto ag = state.session.score->right_goals;
            if ((last_home_goals_ && hg > *last_home_goals_) ||
                (last_away_goals_ && ag > *last_away_goals_)) {
                mixer.play_sfx(ClassicAudioCue::crowd_goal_cheer);
            }
            last_home_goals_ = hg;
            last_away_goals_ = ag;
        }
        const bool in_shot_flight = state.session.shot_flight.has_value();
        if (in_shot_flight && !was_shot_flight_) {
            mixer.play_sfx(ClassicAudioCue::ball_kick_shot);
        }
        was_shot_flight_ = in_shot_flight;

        const bool in_special_choosing = state.session.special_move_context &&
            state.session.special_move_context->menu &&
            state.session.special_move_context->menu->stage == SpecialMoveMenuStage::choosing;
        if (in_special_choosing && !was_special_choosing_) {
            mixer.play_sfx(ClassicAudioCue::special_shot_charge);
        } else if (!in_special_choosing && was_special_choosing_ &&
                   state.session.special_move_context.has_value()) {
            mixer.play_sfx(ClassicAudioCue::special_shot_roar);
        }
        was_special_choosing_ = in_special_choosing;

        if (last_phase_ != state.session.phase) {
            last_phase_ = state.session.phase;
            if (state.session.phase == FieldSessionPhase::goal_celebration_pending) {
                mixer.play_sfx(ClassicAudioCue::crowd_goal_cheer);
            } else if (state.session.phase == FieldSessionPhase::period_end ||
                       state.session.phase == FieldSessionPhase::match_result_pending) {
                mixer.play_sfx(ClassicAudioCue::referee_whistle_long);
            } else if (state.session.phase == FieldSessionPhase::goal_kickoff_pending ||
                       state.session.phase == FieldSessionPhase::restart_action_poll) {
                mixer.play_sfx(ClassicAudioCue::referee_whistle_short);
            } else if (state.session.phase == FieldSessionPhase::keeper_possession) {
                mixer.play_sfx(ClassicAudioCue::keeper_catch);
            } else if (state.session.phase == FieldSessionPhase::keeper_punch_recovery) {
                mixer.play_sfx(ClassicAudioCue::keeper_punch);
            }
        }
        if (pass_outcome && last_pass_sequence_ != state.last_sequence) {
            last_pass_sequence_ = state.last_sequence;
            mixer.play_sfx(pass_outcome->kind == PassOutcomeKind::intercepted
                ? ClassicAudioCue::tackle_impact
                : ClassicAudioCue::ball_kick_pass);
        }
    }

private:
    std::optional<FieldSessionPhase> last_phase_{};
    std::optional<std::uint64_t> last_pass_sequence_{};
    std::optional<std::uint8_t> last_home_goals_{};
    std::optional<std::uint8_t> last_away_goals_{};
    bool was_shot_flight_ = false;
    bool was_special_choosing_ = false;
};

} // namespace captain
