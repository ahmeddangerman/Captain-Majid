#pragma once

#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_chiptune_host_bridge.hpp"
#include "captain/match_runtime.hpp"
#include "captain/pass_outcome.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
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
        if (target >= kMaxSfxVoices) {
            target = oldest_idx;
        }
        if (target >= kMaxSfxVoices) {
            return; // unreachable (oldest_idx < kMaxSfxVoices); keeps static analysis bounds-exact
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

// ============================================================================
// Live NES chiptune bridge glue (ClassicChiptuneHostBridge active by default)
// ============================================================================

// Fixed mono scratch block used to mix ClassicChiptuneHostBridge PCM into the
// host's interleaved stereo stream without any heap allocation on the render path.
inline constexpr std::size_t kClassicLiveChiptuneMixChunkFrames = 256u;

// Maps one ClassicAudioMixer BGM cue onto the bridge's standard mod audio_pack
// cue names ("bgm_sao_paulo", ...). Returns the number of names written.
// Cues without an honest bridge theme equivalent (pre_match_briefing,
// penalty_area_tension_bgm) map to nothing; while such a WAV is actually playing
// the host adds the bridge's live theme bit dynamically instead.
inline std::size_t classic_live_chiptune_cue_names_for_audio_cue(
    ClassicAudioCue cue,
    std::array<std::string_view, 4>& names_out) noexcept {
    switch (cue) {
    case ClassicAudioCue::title_theme:
        names_out[0] = "bgm_title";
        return 1u;
    case ClassicAudioCue::home_possession_bgm:
    case ClassicAudioCue::away_possession_bgm:
        names_out[0] = "bgm_sao_paulo";
        names_out[1] = "bgm_japan_youth";
        names_out[2] = "bgm_world_youth";
        names_out[3] = "bgm_brazil_final";
        return 4u;
    case ClassicAudioCue::special_duel_bgm:
        names_out[0] = "bgm_rival_duel";
        names_out[1] = "bgm_special_shot";
        return 2u;
    case ClassicAudioCue::halftime_tactics_bgm:
        names_out[0] = "bgm_halftime";
        return 1u;
    case ClassicAudioCue::victory_result_bgm:
        names_out[0] = "bgm_victory";
        return 1u;
    case ClassicAudioCue::defeat_result_bgm:
        names_out[0] = "bgm_defeat";
        return 1u;
    case ClassicAudioCue::penalty_shootout_bgm:
        names_out[0] = "bgm_penalty";
        return 1u;
    case ClassicAudioCue::pre_match_briefing:
    case ClassicAudioCue::penalty_area_tension_bgm:
    default:
        return 0u;
    }
}

// Builds the bridge custom_pack_track_mask from the mixer's loaded --audio-pack
// BGM WAV overrides via build_custom_pack_track_mask_from_cue_names. Zero-alloc.
inline std::uint32_t classic_live_chiptune_custom_pack_mask(const ClassicAudioMixer& mixer) noexcept {
    std::array<std::string_view, 32> names{};
    std::size_t count = 0u;
    for (const ClassicAudioCue cue : all_classic_audio_cues()) {
        if (!is_bgm_audio_cue(cue) || !mixer.has_override(cue)) {
            continue;
        }
        std::array<std::string_view, 4> cue_names{};
        const std::size_t n = classic_live_chiptune_cue_names_for_audio_cue(cue, cue_names);
        for (std::size_t i = 0u; i < n && count < names.size(); ++i) {
            names[count++] = cue_names[i];
        }
    }
    std::uint32_t mask = 0u;
    if (!build_custom_pack_track_mask_from_cue_names(names.data(), count, mask)) {
        return 0u;
    }
    return mask;
}

// WAV --audio-pack cue that may replace the SFX layer of a live bridge event.
inline constexpr std::optional<ClassicAudioCue> classic_audio_cue_for_live_event(
    ClassicHostAudioEventKind ev) noexcept {
    switch (ev) {
    case ClassicHostAudioEventKind::menu_cursor: return ClassicAudioCue::menu_cursor;
    case ClassicHostAudioEventKind::menu_confirm: return ClassicAudioCue::menu_confirm;
    case ClassicHostAudioEventKind::menu_cancel: return ClassicAudioCue::menu_cancel;
    case ClassicHostAudioEventKind::whistle_kickoff: return ClassicAudioCue::referee_whistle_short;
    case ClassicHostAudioEventKind::whistle_halftime: return ClassicAudioCue::referee_whistle_long;
    case ClassicHostAudioEventKind::whistle_fulltime: return ClassicAudioCue::referee_whistle_long;
    case ClassicHostAudioEventKind::pass_kick: return ClassicAudioCue::ball_kick_pass;
    case ClassicHostAudioEventKind::tackle_clash: return ClassicAudioCue::tackle_impact;
    case ClassicHostAudioEventKind::special_shot_charge: return ClassicAudioCue::special_shot_charge;
    case ClassicHostAudioEventKind::special_shot_launch: return ClassicAudioCue::ball_kick_shot;
    case ClassicHostAudioEventKind::keeper_catch: return ClassicAudioCue::keeper_catch;
    case ClassicHostAudioEventKind::keeper_dive: return ClassicAudioCue::player_blow_away;
    case ClassicHostAudioEventKind::goal_scored: return ClassicAudioCue::crowd_goal_cheer;
    case ClassicHostAudioEventKind::goal_post_clang: return ClassicAudioCue::goal_post_clang;
    case ClassicHostAudioEventKind::none:
    case ClassicHostAudioEventKind::menu_error:
    case ClassicHostAudioEventKind::password_valid:
    case ClassicHostAudioEventKind::dribble_step:
    case ClassicHostAudioEventKind::near_shot_miss:
    case ClassicHostAudioEventKind::level_up:
    case ClassicHostAudioEventKind::stage_clear:
    case ClassicHostAudioEventKind::rival_intro:
    default:
        return std::nullopt;
    }
}

// Legacy procedural-synth SFX used when the live bridge is disabled.
inline constexpr std::optional<ClassicChiptuneSfx> classic_legacy_sfx_for_live_event(
    ClassicHostAudioEventKind ev) noexcept {
    switch (ev) {
    case ClassicHostAudioEventKind::menu_cursor: return ClassicChiptuneSfx::menu_cursor;
    case ClassicHostAudioEventKind::menu_confirm: return ClassicChiptuneSfx::menu_confirm;
    case ClassicHostAudioEventKind::menu_cancel: return ClassicChiptuneSfx::menu_cancel;
    case ClassicHostAudioEventKind::menu_error: return ClassicChiptuneSfx::menu_cancel;
    case ClassicHostAudioEventKind::password_valid: return ClassicChiptuneSfx::menu_confirm;
    case ClassicHostAudioEventKind::whistle_kickoff: return ClassicChiptuneSfx::whistle_short;
    case ClassicHostAudioEventKind::whistle_halftime: return ClassicChiptuneSfx::whistle_long;
    case ClassicHostAudioEventKind::whistle_fulltime: return ClassicChiptuneSfx::whistle_long;
    case ClassicHostAudioEventKind::pass_kick: return ClassicChiptuneSfx::pass_blip;
    case ClassicHostAudioEventKind::tackle_clash: return ClassicChiptuneSfx::tackle_clash;
    case ClassicHostAudioEventKind::special_shot_charge: return ClassicChiptuneSfx::special_shot_charge;
    case ClassicHostAudioEventKind::special_shot_launch: return ClassicChiptuneSfx::kick_thump;
    case ClassicHostAudioEventKind::keeper_catch: return ClassicChiptuneSfx::keeper_catch_thud;
    case ClassicHostAudioEventKind::keeper_dive: return ClassicChiptuneSfx::keeper_dive_whoosh;
    case ClassicHostAudioEventKind::goal_scored: return ClassicChiptuneSfx::crowd_roar_swell;
    case ClassicHostAudioEventKind::goal_post_clang: return ClassicChiptuneSfx::post_clang;
    case ClassicHostAudioEventKind::stage_clear: return ClassicChiptuneSfx::trophy_fanfare;
    case ClassicHostAudioEventKind::none:
    case ClassicHostAudioEventKind::dribble_step:
    case ClassicHostAudioEventKind::near_shot_miss:
    case ClassicHostAudioEventKind::level_up:
    case ClassicHostAudioEventKind::rival_intro:
    default:
        return std::nullopt;
    }
}

// Bridge event whose stinger/crowd layer accompanies a legacy procedural SFX cue.
inline constexpr ClassicHostAudioEventKind classic_live_event_for_legacy_sfx(
    ClassicChiptuneSfx sfx,
    bool fulltime_context) noexcept {
    switch (sfx) {
    case ClassicChiptuneSfx::whistle_short: return ClassicHostAudioEventKind::whistle_kickoff;
    case ClassicChiptuneSfx::whistle_long:
        return fulltime_context ? ClassicHostAudioEventKind::whistle_fulltime
                                : ClassicHostAudioEventKind::whistle_halftime;
    case ClassicChiptuneSfx::special_shot_charge: return ClassicHostAudioEventKind::special_shot_charge;
    case ClassicChiptuneSfx::crowd_roar_swell: return ClassicHostAudioEventKind::goal_scored;
    case ClassicChiptuneSfx::post_clang: return ClassicHostAudioEventKind::goal_post_clang;
    case ClassicChiptuneSfx::trophy_fanfare: return ClassicHostAudioEventKind::stage_clear;
    case ClassicChiptuneSfx::kick_thump: return ClassicHostAudioEventKind::special_shot_launch;
    case ClassicChiptuneSfx::pass_blip: return ClassicHostAudioEventKind::pass_kick;
    case ClassicChiptuneSfx::tackle_clash: return ClassicHostAudioEventKind::tackle_clash;
    case ClassicChiptuneSfx::keeper_dive_whoosh: return ClassicHostAudioEventKind::keeper_dive;
    case ClassicChiptuneSfx::keeper_catch_thud: return ClassicHostAudioEventKind::keeper_catch;
    case ClassicChiptuneSfx::menu_cursor: return ClassicHostAudioEventKind::menu_cursor;
    case ClassicChiptuneSfx::menu_confirm: return ClassicHostAudioEventKind::menu_confirm;
    case ClassicChiptuneSfx::menu_cancel: return ClassicHostAudioEventKind::menu_cancel;
    case ClassicChiptuneSfx::net_swish:
    default:
        return ClassicHostAudioEventKind::none;
    }
}

inline std::uint8_t classic_live_volume_percent(float volume) noexcept {
    const float clamped = std::clamp(volume, 0.0f, 1.0f);
    return static_cast<std::uint8_t>(std::lround(clamped * 100.0f));
}

namespace detail {

// Heap-held live bridge runtime: keeps sizeof(ClassicHostAudioEngine) small for
// Win32 / analyze stack budgets. Allocated once at construction (never on the
// render/sync/dispatch path); copies deep-copy the deterministic bridge state.
struct ClassicLiveChiptuneRuntime {
    ClassicChiptuneHostBridge bridge{kClassicChiptuneSampleRate};
    std::array<std::int16_t, kClassicLiveChiptuneMixChunkFrames> mono_scratch{};
    ClassicReplayScrubMode scrub_mode = ClassicReplayScrubMode::normal;
    bool paused = false;
    bool fulltime_context = false;
    std::uint32_t pack_track_mask = 0u;
};

class ClassicLiveChiptuneHolder {
public:
    ClassicLiveChiptuneHolder() : ptr_(std::make_unique<ClassicLiveChiptuneRuntime>()) {}
    ClassicLiveChiptuneHolder(const ClassicLiveChiptuneHolder& other)
        : ptr_(std::make_unique<ClassicLiveChiptuneRuntime>(*other.ptr_)) {}
    ClassicLiveChiptuneHolder(ClassicLiveChiptuneHolder&& other)
        : ptr_(std::make_unique<ClassicLiveChiptuneRuntime>(*other.ptr_)) {}
    ClassicLiveChiptuneHolder& operator=(const ClassicLiveChiptuneHolder& other) {
        if (this != &other) {
            *ptr_ = *other.ptr_;
        }
        return *this;
    }
    ClassicLiveChiptuneHolder& operator=(ClassicLiveChiptuneHolder&& other) {
        if (this != &other) {
            *ptr_ = *other.ptr_;
        }
        return *this;
    }
    ~ClassicLiveChiptuneHolder() = default;

    ClassicLiveChiptuneRuntime& get() noexcept { return *ptr_; }
    const ClassicLiveChiptuneRuntime& get() const noexcept { return *ptr_; }

private:
    std::unique_ptr<ClassicLiveChiptuneRuntime> ptr_;
};

} // namespace detail

// Coordinates procedural 4-channel NES chiptune synthesis with ClassicAudioMixer
// WAV pack overrides (--audio-pack / --mod-pack), volume sliders, mute, and --no-audio.
//
// The live ClassicChiptuneHostBridge (34-stage BGM director, 16 SFX, 6 stingers,
// crowd ambience, urgency tempo ramp, Replay Theater scrub ducking) is ACTIVE BY
// DEFAULT: whenever the mixer is not headless-silent (--no-audio) it owns the
// chiptune BGM unless the current theme is overridden by an --audio-pack WAV, in
// which case the WAV (or the legacy procedural track as fallback) plays instead.
// Exactly one BGM source is audible at a time. Legacy play_sfx() keeps its
// procedural/WAV SFX voices and forwards only the bridge's stinger/crowd layer;
// dispatch_live_cue() sends the complete cue through the bridge.
class ClassicHostAudioEngine {
public:
    void reset() noexcept {
        reset_live_chiptune();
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
        duck_bgm_layers(release_frames, target_q12, hold_frames);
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
            host_audio.stop_live_chiptune_voices();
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
            duck_bgm_layers(32u, 2662, 8u);
            synth_.trigger_sfx(ClassicChiptuneSfx::whistle_short, 0, 180u);
        }
    }

    void notify_story_voice_dub(ClassicAudioMixer& mixer, bool play_blip = false) {
        duck_bgm_layers(45u, 2662, 12u);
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
        apply_sfx_bgm_duck(sfx);
        forward_live_extras(classic_live_event_for_legacy_sfx(sfx, live_.get().fulltime_context), mixer);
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
        live_.get().fulltime_context =
            flow.stage == ClassicMatchFlowStage::finished ||
            state.session.phase == FieldSessionPhase::match_result_pending;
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

        // Live bridge BGM director follows the same snapshot; the mixer WAV decision
        // above feeds the custom-pack mask so only one BGM source is ever audible.
        {
            ClassicHostAudioFrameInput live_input = build_live_chiptune_frame_input(
                state, flow, story_active, boss_overdrive_active, allow_boss_overdrive);
            live_input.scrub_mode = live_.get().scrub_mode;
            live_input.paused = live_.get().paused;
            (void)sync_live_chiptune(live_input, mixer);
        }

        const bool overdrive_now = allow_boss_overdrive && boss_overdrive_active;
        if (overdrive_now && !was_boss_overdrive_) {
            play_sfx(ClassicChiptuneSfx::special_shot_charge, mixer, 0.0f, 0.9f);
        }
        was_boss_overdrive_ = overdrive_now;

        if (story_active && !was_story_active_) {
            duck_bgm_layers(45u, 2662, 12u);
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
        // When the live bridge owns BGM the legacy procedural track keeps its cursor
        // and telemetry but contributes no BGM samples (one audible BGM source).
        const std::int32_t legacy_bgm_q12 = live_chiptune_owns_bgm() ? 0 : bgm_q12;
        synth_.render_frames(interleaved_stereo_out, frame_count, master_q12, legacy_bgm_q12, sfx_q12);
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
        mix_live_chiptune_into(mixer, interleaved_stereo_out, frame_count, bgm_q12 > 0 || sfx_q12 > 0);
    }

    std::vector<std::int16_t> render_frames(ClassicAudioMixer& mixer, std::size_t frame_count) {
        std::vector<std::int16_t> out(frame_count * 2u, 0);
        if (frame_count > 0u) {
            render_frames(mixer, out.data(), frame_count);
        }
        return out;
    }

    // ------------------------------------------------------------------------
    // Live ClassicChiptuneHostBridge API (active by default)
    // ------------------------------------------------------------------------

    void set_live_chiptune_enabled(bool enabled) noexcept {
        if (live_enabled_ && !enabled) {
            reset_live_chiptune();
        }
        live_enabled_ = enabled;
    }
    bool live_chiptune_enabled() const noexcept { return live_enabled_; }

    ClassicChiptuneHostBridge& live_chiptune() noexcept { return live_.get().bridge; }
    const ClassicChiptuneHostBridge& live_chiptune() const noexcept { return live_.get().bridge; }
    ClassicHostAudioBridgeStatus live_chiptune_status() const noexcept { return live_.get().bridge.status(); }

    // True when the bridge sequencer is the audible BGM source (synced, playing, and
    // the active theme is not overridden by an --audio-pack WAV).
    bool live_chiptune_owns_bgm() const noexcept {
        if (!live_enabled_) {
            return false;
        }
        const auto& bridge = live_.get().bridge;
        return bridge.status().sync_tick_count > 0u &&
            bridge.sequencer().is_playing() &&
            !bridge.sequencer().is_overridden_by_custom_pack();
    }

    // Replay Theater integration (slow_mo halves tempo, pause_scrub fades BGM out).
    void set_live_scrub_mode(ClassicReplayScrubMode mode) noexcept { live_.get().scrub_mode = mode; }
    ClassicReplayScrubMode live_scrub_mode() const noexcept { return live_.get().scrub_mode; }
    void set_live_paused(bool paused) noexcept { live_.get().paused = paused; }
    bool live_paused() const noexcept { return live_.get().paused; }

    void stop_live_chiptune_voices() noexcept {
        auto& seq = live_.get().bridge.sequencer();
        seq.stop_all_sfx();
        seq.stop_stinger();
    }

    // Read-only Classic snapshot -> bridge frame input (pure, zero-alloc).
    static ClassicHostAudioFrameInput build_live_chiptune_frame_input(
        const MatchRuntimeState& state,
        const ClassicMatchFlowState& flow,
        bool story_active,
        bool boss_overdrive_active,
        bool allow_boss_overdrive) noexcept {
        const auto& session = state.session;
        ClassicHostAudioFrameInput in{};
        const std::uint8_t stage_index = std::min<std::uint8_t>(flow.original.stage, std::uint8_t{33u});
        in.stage_number = static_cast<std::uint8_t>(stage_index + 1u);

        const bool in_penalties =
            flow.stage == ClassicMatchFlowStage::penalties || session.original_penalty.has_value();
        if (in_penalties) {
            in.period = 5u;
        } else {
            switch (flow.period) {
            case ClassicMatchPeriod::second_half: in.period = 2u; break;
            case ClassicMatchPeriod::extra_first_half: in.period = 3u; break;
            case ClassicMatchPeriod::extra_second_half: in.period = 4u; break;
            case ClassicMatchPeriod::first_half:
            default: in.period = 1u; break;
            }
        }

        // Remaining 0 means "clock not running" (same rule as the legacy director).
        const std::uint16_t rem = session.current.clock.remaining;
        in.clock_seconds_remaining = (rem == 0u) ? std::uint16_t{180u} : rem;

        const int left = session.score ? static_cast<int>(session.score->left_goals)
                                       : static_cast<int>(flow.home_goals);
        const int right = session.score ? static_cast<int>(session.score->right_goals)
                                        : static_cast<int>(flow.away_goals);
        in.goal_diff = static_cast<std::int8_t>(std::clamp(left - right, -127, 127));

        const bool boss_now = allow_boss_overdrive && boss_overdrive_active;
        in.is_boss_or_rival_match = boss_now;
        in.is_sudden_death = session.original_penalty.has_value() &&
            session.original_penalty->stage == ClassicOriginalPenaltyStage::sudden_death_presentation;

        const bool in_special_choosing = session.special_move_context &&
            session.special_move_context->menu &&
            session.special_move_context->menu->stage == SpecialMoveMenuStage::choosing;

        if (flow.stage == ClassicMatchFlowStage::finished ||
            session.phase == FieldSessionPhase::match_result_pending) {
            in.flow_state = (left >= right) ? ClassicHostMatchFlowState::victory_result
                                            : ClassicHostMatchFlowState::defeat_result;
        } else if (in_penalties) {
            in.flow_state = ClassicHostMatchFlowState::penalty_shootout;
        } else if (story_active ||
                   flow.stage == ClassicMatchFlowStage::interval ||
                   session.phase == FieldSessionPhase::restart_tactics ||
                   session.phase == FieldSessionPhase::period_end ||
                   (session.phase >= FieldSessionPhase::observed_period_display &&
                    session.phase <= FieldSessionPhase::observed_interval_restart)) {
            in.flow_state = ClassicHostMatchFlowState::halftime_tactics;
        } else if (boss_now) {
            in.flow_state = ClassicHostMatchFlowState::rival_duel;
        } else if (in_special_choosing) {
            in.flow_state = ClassicHostMatchFlowState::special_shot_cinematic;
        } else if (in.period >= 3u) {
            in.flow_state = ClassicHostMatchFlowState::extra_time;
        } else if (session.phase == FieldSessionPhase::goal_kickoff_pending) {
            in.flow_state = ClassicHostMatchFlowState::kickoff;
        } else {
            in.flow_state = ClassicHostMatchFlowState::field_play;
        }
        return in;
    }

    // Syncs the live bridge from an explicit frame snapshot (menus, Replay Theater,
    // custom hosts). --no-audio leaves the bridge untouched. Zero-alloc.
    ClassicHostAudioBridgeStatus sync_live_chiptune(
        const ClassicHostAudioFrameInput& input,
        const ClassicAudioMixer& mixer) noexcept {
        auto& rt = live_.get();
        if (!live_enabled_ || mixer.is_headless_silent()) {
            return rt.bridge.status();
        }
        (void)rt.bridge.set_sample_rate(mixer.sample_rate());
        apply_live_gains(mixer);
        (void)rt.bridge.sync_simulation_state(input);
        std::uint32_t mask = classic_live_chiptune_custom_pack_mask(mixer);
        if (mixer.current_bgm().has_value()) {
            // A WAV BGM is audible right now: the live theme must yield to it.
            mask |= classic_chiptune_theme_mask_bit(rt.bridge.sequencer().current_theme());
        }
        if (mask != rt.pack_track_mask || mask != rt.bridge.status().custom_pack_track_mask) {
            if (mask == 0u) {
                rt.bridge.clear_custom_pack();
            } else {
                rt.bridge.set_custom_pack_track_mask(mask, true, ClassicBgmSourceFormat::custom_wav);
            }
            rt.pack_track_mask = mask;
        }
        return rt.bridge.status();
    }

    // Dispatches one discrete gameplay/UI cue through the live bridge (SFX +
    // stinger + crowd layers). A WAV --audio-pack override replaces only the SFX
    // layer. Falls back to the legacy procedural synth when the bridge is disabled.
    void dispatch_live_cue(ClassicHostAudioEventKind ev, ClassicAudioMixer& mixer) {
        if (ev == ClassicHostAudioEventKind::none || mixer.is_headless_silent() || mixer.is_muted()) {
            return;
        }
        if (!live_enabled_) {
            if (const auto legacy = classic_legacy_sfx_for_live_event(ev)) {
                play_sfx(*legacy, mixer);
            }
            return;
        }
        if (const auto legacy = classic_legacy_sfx_for_live_event(ev)) {
            apply_sfx_bgm_duck(*legacy);
        }
        apply_live_gains(mixer);
        const auto wav = classic_audio_cue_for_live_event(ev);
        if (wav && mixer.has_override(*wav)) {
            mixer.play_sfx(*wav, 0.0f, 1.0f);
            forward_live_extras(ev, mixer);
            return;
        }
        live_.get().bridge.dispatch_event(ev);
    }

private:
    void reset_live_chiptune() noexcept {
        auto& rt = live_.get();
        rt.bridge.reset();
        rt.bridge.clear_custom_pack();
        rt.mono_scratch.fill(0);
        rt.scrub_mode = ClassicReplayScrubMode::normal;
        rt.paused = false;
        rt.fulltime_context = false;
        rt.pack_track_mask = 0u;
    }

    void apply_live_gains(const ClassicAudioMixer& mixer) noexcept {
        const std::uint8_t master_pct = classic_live_volume_percent(mixer.master_volume());
        const std::uint8_t bgm_pct = classic_live_volume_percent(mixer.bgm_volume());
        const std::uint8_t sfx_pct = classic_live_volume_percent(mixer.sfx_volume());
        auto& bridge = live_.get().bridge;
        if (bridge.master_gain_percent() != master_pct || bridge.bgm_gain_percent() != bgm_pct ||
            bridge.sfx_gain_percent() != sfx_pct || bridge.crowd_gain_percent() != sfx_pct ||
            bridge.stinger_gain_percent() != bgm_pct) {
            // Crowd ambience follows the SFX slider; musical stingers follow BGM.
            bridge.set_channel_mix_percentages(master_pct, bgm_pct, sfx_pct, sfx_pct, bgm_pct);
        }
    }

    // Mirrors legacy BGM ducks onto the bridge sequencer duck envelope.
    void duck_bgm_layers(std::uint32_t release_frames,
                         std::int32_t target_q12,
                         std::uint32_t hold_frames) noexcept {
        synth_.trigger_bgm_duck(release_frames, target_q12, hold_frames);
        if (live_enabled_) {
            const std::uint16_t target = static_cast<std::uint16_t>(
                std::clamp<std::int32_t>(target_q12, 0, static_cast<std::int32_t>(kClassicChiptuneUnityQ12)));
            const std::uint32_t hold_ms = (std::min<std::uint32_t>(hold_frames, 600u) * 1000u) / 60u;
            const std::uint32_t release_ms =
                (std::clamp<std::uint32_t>(release_frames, 1u, 600u) * 1000u) / 60u;
            live_.get().bridge.sequencer().trigger_duck_envelope(target, hold_ms, release_ms);
        }
    }

    void apply_sfx_bgm_duck(ClassicChiptuneSfx sfx) noexcept {
        switch (sfx) {
        case ClassicChiptuneSfx::trophy_fanfare:
        case ClassicChiptuneSfx::crowd_roar_swell:
        case ClassicChiptuneSfx::net_swish:
        case ClassicChiptuneSfx::special_shot_charge:
            duck_bgm_layers(45u, ClassicProceduralChiptuneSynth::kDefaultDuckTargetQ12, 10u);
            break;
        case ClassicChiptuneSfx::whistle_short:
        case ClassicChiptuneSfx::whistle_long:
            duck_bgm_layers(32u, 2662, 8u);
            break;
        case ClassicChiptuneSfx::tackle_clash:
        case ClassicChiptuneSfx::post_clang:
        case ClassicChiptuneSfx::keeper_catch_thud:
        case ClassicChiptuneSfx::keeper_dive_whoosh:
            duck_bgm_layers(22u, 3072, 5u);
            break;
        default:
            break;
        }
    }

    // Stinger + crowd layer of the bridge's dispatch table (mirrors
    // ClassicChiptuneHostBridge::dispatch_event) for cues whose SFX layer is already
    // voiced by the legacy synth or a WAV override, so no SFX is ever doubled.
    void forward_live_extras(ClassicHostAudioEventKind ev, const ClassicAudioMixer& mixer) noexcept {
        if (!live_enabled_ || ev == ClassicHostAudioEventKind::none ||
            mixer.is_headless_silent() || mixer.is_muted()) {
            return;
        }
        apply_live_gains(mixer);
        auto& bridge = live_.get().bridge;
        auto& seq = bridge.sequencer();
        const std::uint16_t stinger_q12 = static_cast<std::uint16_t>(
            (static_cast<std::uint32_t>(bridge.stinger_gain_percent()) * kClassicChiptuneUnityQ12) / 100u);
        const bool crowd = bridge.auto_crowd_enabled();
        switch (ev) {
        case ClassicHostAudioEventKind::password_valid:
            seq.trigger_stinger(ClassicChiptuneStinger::password_valid_chime, stinger_q12);
            break;
        case ClassicHostAudioEventKind::whistle_kickoff:
            if (crowd) {
                seq.set_crowd_envelope(ClassicCrowdEnvelopeKind::kickoff_buzz, 2000u);
            }
            break;
        case ClassicHostAudioEventKind::whistle_halftime:
            seq.trigger_stinger(ClassicChiptuneStinger::whistle_break, stinger_q12);
            break;
        case ClassicHostAudioEventKind::special_shot_charge:
            if (crowd) {
                seq.set_crowd_envelope(ClassicCrowdEnvelopeKind::near_shot_gasp, 1500u);
            }
            break;
        case ClassicHostAudioEventKind::near_shot_miss:
            if (crowd) {
                seq.set_crowd_envelope(ClassicCrowdEnvelopeKind::near_shot_gasp, 1400u);
            }
            break;
        case ClassicHostAudioEventKind::goal_scored:
            seq.trigger_stinger(ClassicChiptuneStinger::goal_sting, stinger_q12);
            if (crowd) {
                seq.set_crowd_envelope(ClassicCrowdEnvelopeKind::goal_swell, 3500u);
            }
            break;
        case ClassicHostAudioEventKind::goal_post_clang:
            if (crowd) {
                seq.set_crowd_envelope(ClassicCrowdEnvelopeKind::near_shot_gasp, 1200u);
            }
            break;
        case ClassicHostAudioEventKind::level_up:
            seq.trigger_stinger(ClassicChiptuneStinger::level_up_jingle, stinger_q12);
            break;
        case ClassicHostAudioEventKind::stage_clear:
            seq.trigger_stinger(ClassicChiptuneStinger::stage_clear_chime, stinger_q12);
            break;
        case ClassicHostAudioEventKind::rival_intro:
            seq.trigger_stinger(ClassicChiptuneStinger::rival_intro_sting, stinger_q12);
            break;
        default:
            break;
        }
    }

    bool live_chiptune_has_output() const noexcept {
        if (!live_enabled_) {
            return false;
        }
        const auto& seq = live_.get().bridge.sequencer();
        return seq.is_playing() || seq.is_stinger_active() || seq.active_sfx_count() > 0u ||
            seq.crowd_envelope() != ClassicCrowdEnvelopeKind::off;
    }

    // Adds the bridge's mono int16 PCM onto both stereo channels in fixed-size
    // blocks; the int32 sum is clamped into [-32767, 32767]. Zero heap allocations.
    void mix_live_chiptune_into(const ClassicAudioMixer& mixer,
                                std::int16_t* interleaved_stereo_out,
                                std::size_t frame_count,
                                bool audible) noexcept {
        if (!live_chiptune_has_output()) {
            return;
        }
        auto& rt = live_.get();
        (void)rt.bridge.set_sample_rate(mixer.sample_rate());
        apply_live_gains(mixer);
        std::size_t done = 0u;
        while (done < frame_count) {
            const std::size_t n = std::min(kClassicLiveChiptuneMixChunkFrames, frame_count - done);
            rt.bridge.render_pcm_frames(rt.mono_scratch.data(), n);
            if (audible) {
                std::int16_t* out = interleaved_stereo_out + done * 2u;
                for (std::size_t i = 0u; i < n; ++i) {
                    const std::int32_t live = static_cast<std::int32_t>(rt.mono_scratch[i]);
                    out[i * 2u] = clamp_chiptune_pcm_i16(static_cast<std::int32_t>(out[i * 2u]) + live);
                    out[i * 2u + 1u] =
                        clamp_chiptune_pcm_i16(static_cast<std::int32_t>(out[i * 2u + 1u]) + live);
                }
            }
            done += n;
        }
    }

    detail::ClassicLiveChiptuneHolder live_{};
    bool live_enabled_ = true;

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

// ============================================================================
// Live chiptune self-check (captain.classic.chiptune_self_check.v1)
// ============================================================================

inline constexpr std::string_view kClassicChiptuneSelfCheckSchema = "captain.classic.chiptune_self_check.v1";

struct ClassicChiptuneSelfCheckReport {
    std::string schema{kClassicChiptuneSelfCheckSchema};
    std::uint32_t sample_rate = kClassicChiptuneSampleRate;
    std::uint32_t frames_per_scenario = 0u;
    std::uint32_t stage_count = 34u;
    std::uint32_t stage_theme_valid_count = 0u;
    std::uint32_t theme_count = static_cast<std::uint32_t>(kClassicChiptuneThemeCount);
    std::uint32_t themes_rendered_nonzero = 0u;
    std::uint32_t sfx_cue_count = static_cast<std::uint32_t>(kClassicChiptuneSfxCueCount);
    std::uint32_t sfx_cues_nonzero = 0u;
    std::uint32_t stinger_count = static_cast<std::uint32_t>(kClassicChiptuneStingerCount);
    std::uint32_t stingers_nonzero = 0u;
    std::uint32_t event_count = static_cast<std::uint32_t>(kClassicHostAudioEventCount - 1u);
    std::uint32_t events_with_output = 0u;
    std::uint32_t custom_pack_track_mask = 0u;
    std::uint32_t peak_pcm_abs = 0u;
    std::uint64_t stage_bgm_digest = 0u;
    std::uint64_t sfx_digest = 0u;
    std::uint64_t stinger_digest = 0u;
    std::uint64_t event_digest = 0u;
    std::uint64_t ducking_digest = 0u;
    std::uint64_t custom_pack_digest = 0u;
    std::uint64_t pcm_digest = 0u;
    bool peak_limit_valid = false;
    bool deterministic_pcm_match = false;
    bool stage_mapping_ok = false;
    bool ducking_ok = false;
    bool slow_mo_ok = false;
    bool pause_scrub_ok = false;
    bool custom_pack_mask_ok = false;
    bool custom_pack_fallback_ok = false;
    bool live_default_active_ok = false;
    bool no_audio_silence_ok = false;
    bool all_checks_passed = false;
};

namespace detail {

inline std::uint64_t chiptune_self_check_fold(std::uint64_t acc, std::uint64_t digest) noexcept {
    for (unsigned shift = 0u; shift < 64u; shift += 8u) {
        acc ^= static_cast<std::uint8_t>((digest >> shift) & 0xFFu);
        acc *= 0x100000001B3ULL;
    }
    return acc;
}

struct ChiptuneSelfCheckPcmStats {
    std::uint64_t digest = 0u;
    std::uint32_t peak = 0u;
    std::uint64_t sum_abs = 0u;
    bool nonzero = false;
};

inline ChiptuneSelfCheckPcmStats chiptune_self_check_stats(const std::vector<std::int16_t>& pcm) noexcept {
    ChiptuneSelfCheckPcmStats st{};
    st.digest = fnv1a_64_pcm(pcm.data(), pcm.size());
    for (std::size_t i = 0u; i < pcm.size(); ++i) {
        const std::int32_t v = static_cast<std::int32_t>(pcm[i]);
        const std::uint32_t a = static_cast<std::uint32_t>(v < 0 ? -v : v);
        st.peak = std::max(st.peak, a);
        st.sum_abs += a;
        if (a != 0u) {
            st.nonzero = true;
        }
    }
    return st;
}

inline ClassicHostAudioFrameInput chiptune_self_check_input(
    ClassicHostMatchFlowState flow_state,
    std::uint8_t stage_number) noexcept {
    ClassicHostAudioFrameInput in{};
    in.stage_number = stage_number;
    in.period = (flow_state == ClassicHostMatchFlowState::penalty_shootout) ? std::uint8_t{5u} : std::uint8_t{1u};
    in.clock_seconds_remaining = 180u;
    in.flow_state = flow_state;
    return in;
}

inline void run_classic_chiptune_self_check_pass(
    std::size_t frames,
    ClassicChiptuneSelfCheckReport& rep) {
    rep.frames_per_scenario = static_cast<std::uint32_t>(frames);
    std::vector<std::int16_t> pcm(frames, 0);
    std::uint32_t peak = 0u;
    auto render = [&](ClassicChiptuneHostBridge& bridge) {
        std::fill(pcm.begin(), pcm.end(), std::int16_t{0});
        bridge.render_pcm_frames(pcm.data(), pcm.size());
        const auto st = chiptune_self_check_stats(pcm);
        peak = std::max(peak, st.peak);
        return st;
    };
    auto fresh_bridge = [](bool auto_crowd) {
        auto bridge = std::make_unique<ClassicChiptuneHostBridge>(kClassicChiptuneSampleRate);
        bridge->set_auto_crowd_enabled(auto_crowd);
        return bridge;
    };

    // 1. 34-stage arc mapping + all 12 themes rendered by the live director.
    std::uint32_t stage_valid = 0u;
    for (std::uint8_t s = 1u; s <= 34u; ++s) {
        ClassicBgmDirectorContext ctx{};
        ctx.stage_number = s;
        ctx.phase = ClassicBgmMatchPhase::kickoff_or_field_play;
        ctx.clock_seconds_remaining = 180u;
        const auto d = select_classic_bgm_theme_for_context(ctx);
        const ClassicChiptuneTheme expected = (s >= 34u) ? ClassicChiptuneTheme::brazil_final_match
            : (s >= 16u) ? ClassicChiptuneTheme::world_youth_match
            : (s >= 7u) ? ClassicChiptuneTheme::japan_youth_match
            : ClassicChiptuneTheme::sao_paulo_match;
        if (d.stage_valid && d.theme == expected) {
            ++stage_valid;
        }
    }
    rep.stage_theme_valid_count = stage_valid;
    rep.stage_mapping_ok = (stage_valid == 34u);

    struct ThemeProbe {
        ClassicChiptuneTheme theme;
        ClassicHostMatchFlowState flow;
        std::uint8_t stage;
    };
    const std::array<ThemeProbe, kClassicChiptuneThemeCount> probes{{
        {ClassicChiptuneTheme::title_theme, ClassicHostMatchFlowState::title, 1u},
        {ClassicChiptuneTheme::password_menu, ClassicHostMatchFlowState::password_menu, 1u},
        {ClassicChiptuneTheme::sao_paulo_match, ClassicHostMatchFlowState::field_play, 1u},
        {ClassicChiptuneTheme::japan_youth_match, ClassicHostMatchFlowState::field_play, 7u},
        {ClassicChiptuneTheme::world_youth_match, ClassicHostMatchFlowState::field_play, 16u},
        {ClassicChiptuneTheme::brazil_final_match, ClassicHostMatchFlowState::field_play, 34u},
        {ClassicChiptuneTheme::rival_duel_tension, ClassicHostMatchFlowState::rival_duel, 12u},
        {ClassicChiptuneTheme::special_shot_climax, ClassicHostMatchFlowState::special_shot_cinematic, 20u},
        {ClassicChiptuneTheme::halftime_tactics, ClassicHostMatchFlowState::halftime_tactics, 3u},
        {ClassicChiptuneTheme::victory_fanfare, ClassicHostMatchFlowState::victory_result, 34u},
        {ClassicChiptuneTheme::defeat_reflect, ClassicHostMatchFlowState::defeat_result, 9u},
        {ClassicChiptuneTheme::penalty_shootout, ClassicHostMatchFlowState::penalty_shootout, 28u},
    }};
    std::uint64_t stage_digest = 0xCBF29CE484222325ULL;
    std::uint32_t themes_ok = 0u;
    for (const auto& probe : probes) {
        auto bridge = fresh_bridge(false);
        const auto status = bridge->sync_simulation_state(chiptune_self_check_input(probe.flow, probe.stage));
        const auto st = render(*bridge);
        if (status.active_bgm_theme == probe.theme && st.nonzero) {
            ++themes_ok;
        }
        stage_digest = chiptune_self_check_fold(stage_digest, st.digest);
    }
    rep.themes_rendered_nonzero = themes_ok;
    rep.stage_bgm_digest = stage_digest;

    // 2. All 16 SFX cues.
    std::uint64_t sfx_digest = 0xCBF29CE484222325ULL;
    std::uint32_t sfx_ok = 0u;
    for (const ClassicChiptuneSfxCue cue : all_classic_chiptune_sfx_cues()) {
        auto bridge = fresh_bridge(false);
        bridge->sequencer().trigger_sfx(cue);
        const auto st = render(*bridge);
        if (st.nonzero) {
            ++sfx_ok;
        }
        sfx_digest = chiptune_self_check_fold(sfx_digest, st.digest);
    }
    rep.sfx_cues_nonzero = sfx_ok;
    rep.sfx_digest = sfx_digest;

    // 3. All 6 match stingers.
    std::uint64_t stinger_digest = 0xCBF29CE484222325ULL;
    std::uint32_t stingers_ok = 0u;
    for (const ClassicChiptuneStinger stinger : all_classic_chiptune_stingers()) {
        auto bridge = fresh_bridge(false);
        bridge->sequencer().trigger_stinger(stinger);
        const auto st = render(*bridge);
        if (st.nonzero) {
            ++stingers_ok;
        }
        stinger_digest = chiptune_self_check_fold(stinger_digest, st.digest);
    }
    rep.stingers_nonzero = stingers_ok;
    rep.stinger_digest = stinger_digest;

    // 4. Every discrete gameplay/UI cue dispatched through the bridge.
    std::uint64_t event_digest = 0xCBF29CE484222325ULL;
    std::uint32_t events_ok = 0u;
    for (std::size_t bit = 1u; bit < kClassicHostAudioEventCount; ++bit) {
        auto bridge = fresh_bridge(true);
        bridge->set_bgm_gain_percent(0u);
        bridge->dispatch_event(static_cast<ClassicHostAudioEventKind>(bit));
        const auto status = bridge->status();
        const bool reacted = status.active_sfx_count > 0u || status.stinger_active ||
            status.active_crowd != ClassicCrowdEnvelopeKind::off;
        const auto st = render(*bridge);
        if (reacted && st.nonzero) {
            ++events_ok;
        }
        event_digest = chiptune_self_check_fold(event_digest, st.digest);
    }
    rep.events_with_output = events_ok;
    rep.event_digest = event_digest;

    // 5. Ducking envelope, Replay Theater slow_mo tempo and pause_scrub fade.
    std::uint64_t duck_digest = 0xCBF29CE484222325ULL;
    {
        const auto field = chiptune_self_check_input(ClassicHostMatchFlowState::field_play, 1u);
        auto dry = fresh_bridge(false);
        auto ducked = fresh_bridge(false);
        (void)dry->sync_simulation_state(field);
        (void)ducked->sync_simulation_state(field);
        ducked->sequencer().trigger_duck_envelope(1024u, 2000u, 200u);
        const auto dry_st = render(*dry);
        const auto duck_st = render(*ducked);
        rep.ducking_ok = dry_st.sum_abs > 0u && duck_st.sum_abs > 0u && duck_st.sum_abs < dry_st.sum_abs &&
            ducked->status().effective_duck_q12 < kClassicChiptuneUnityQ12;
        duck_digest = chiptune_self_check_fold(duck_digest, duck_st.digest);

        auto slow = fresh_bridge(false);
        (void)slow->sync_simulation_state(field);
        const std::uint16_t normal_tempo = slow->status().tempo_scale_q12;
        auto slow_in = field;
        slow_in.scrub_mode = ClassicReplayScrubMode::slow_mo;
        const auto slow_status = slow->sync_simulation_state(slow_in);
        const auto slow_st = render(*slow);
        const auto back_status = slow->sync_simulation_state(field);
        rep.slow_mo_ok = normal_tempo == kClassicChiptuneUnityQ12 &&
            slow_status.scrub_mode == ClassicReplayScrubMode::slow_mo &&
            slow_status.tempo_scale_q12 == static_cast<std::uint16_t>(kClassicChiptuneUnityQ12 / 2u) &&
            back_status.tempo_scale_q12 == kClassicChiptuneUnityQ12 && slow_st.nonzero;
        duck_digest = chiptune_self_check_fold(duck_digest, slow_st.digest);

        auto pause = fresh_bridge(false);
        (void)pause->sync_simulation_state(field);
        auto pause_in = field;
        pause_in.scrub_mode = ClassicReplayScrubMode::pause_scrub;
        const auto pause_status = pause->sync_simulation_state(pause_in);
        const auto fade_st = render(*pause);
        for (int guard = 0; guard < 256 && pause->sequencer().is_pause_fading(); ++guard) {
            (void)render(*pause);
        }
        const auto held_st = render(*pause);
        (void)pause->sync_simulation_state(field);
        const auto resume_st = render(*pause);
        rep.pause_scrub_ok = pause_status.paused && pause_status.scrub_mode == ClassicReplayScrubMode::pause_scrub &&
            fade_st.nonzero && !held_st.nonzero && resume_st.nonzero;
        duck_digest = chiptune_self_check_fold(duck_digest, fade_st.digest);
        duck_digest = chiptune_self_check_fold(duck_digest, resume_st.digest);
    }
    rep.ducking_digest = duck_digest;

    // 6. Custom --audio-pack fallback mask (synth BGM yields per theme; SFX continue).
    std::uint64_t pack_digest = 0xCBF29CE484222325ULL;
    {
        const std::array<std::string_view, 1> names{{"bgm_sao_paulo"}};
        std::uint32_t mask = 0u;
        const bool built = build_custom_pack_track_mask_from_cue_names(names.data(), names.size(), mask);
        const std::array<std::string_view, 2> bad_names{{"bgm_sao_paulo", "bgm_not_a_theme"}};
        std::uint32_t untouched = 0xA5A5A5A5u;
        const bool rejected = !build_custom_pack_track_mask_from_cue_names(bad_names.data(), bad_names.size(), untouched);
        auto mixer = std::make_unique<ClassicAudioMixer>();
        const std::uint32_t empty_mixer_mask = classic_live_chiptune_custom_pack_mask(*mixer);
        rep.custom_pack_track_mask = mask;
        rep.custom_pack_mask_ok = built && rejected && untouched == 0xA5A5A5A5u && empty_mixer_mask == 0u &&
            mask == classic_chiptune_theme_mask_bit(ClassicChiptuneTheme::sao_paulo_match);

        auto bridge = fresh_bridge(false);
        bridge->set_custom_pack_track_mask(mask, true, ClassicBgmSourceFormat::custom_wav);
        const auto over = bridge->sync_simulation_state(
            chiptune_self_check_input(ClassicHostMatchFlowState::field_play, 1u));
        const auto yielded_st = render(*bridge);
        bridge->dispatch_event(ClassicHostAudioEventKind::pass_kick);
        const auto sfx_st = render(*bridge);
        const auto other = bridge->sync_simulation_state(
            chiptune_self_check_input(ClassicHostMatchFlowState::field_play, 7u));
        const auto fallback_st = render(*bridge);
        rep.custom_pack_fallback_ok = over.bgm_overridden_by_custom_pack &&
            over.bgm_source == BgmPlaybackSource::custom_pack_wav && !yielded_st.nonzero &&
            sfx_st.nonzero && !other.bgm_overridden_by_custom_pack &&
            other.active_bgm_theme == ClassicChiptuneTheme::japan_youth_match && fallback_st.nonzero;
        pack_digest = chiptune_self_check_fold(pack_digest, sfx_st.digest);
        pack_digest = chiptune_self_check_fold(pack_digest, fallback_st.digest);
    }
    rep.custom_pack_digest = pack_digest;

    // 7. Host engine: bridge active by default; --no-audio stays 100% silent.
    {
        auto state = std::make_unique<MatchRuntimeState>();
        state->last_sequence = 1u;
        state->session.current.clock.remaining = 180u;
        ClassicMatchFlowState flow{};
        flow.stage = ClassicMatchFlowStage::playing;

        auto live_mixer = std::make_unique<ClassicAudioMixer>();
        auto live_engine = std::make_unique<ClassicHostAudioEngine>();
        (void)live_engine->sync_match_audio(*state, flow, false, std::nullopt, false, false, *live_mixer);
        std::vector<std::int16_t> stereo(frames * 2u, 0);
        live_engine->render_frames(*live_mixer, stereo.data(), frames);
        const auto live_st = chiptune_self_check_stats(stereo);
        peak = std::max(peak, live_st.peak);
        rep.live_default_active_ok = live_engine->live_chiptune_enabled() &&
            live_engine->live_chiptune_owns_bgm() &&
            live_engine->live_chiptune_status().sync_tick_count == 1u && live_st.nonzero;

        auto silent_mixer = std::make_unique<ClassicAudioMixer>();
        silent_mixer->set_headless_silent(true);
        auto silent_engine = std::make_unique<ClassicHostAudioEngine>();
        (void)silent_engine->sync_match_audio(*state, flow, false, std::nullopt, false, false, *silent_mixer);
        silent_engine->dispatch_live_cue(ClassicHostAudioEventKind::goal_scored, *silent_mixer);
        silent_engine->play_sfx(ClassicChiptuneSfx::whistle_short, *silent_mixer);
        std::fill(stereo.begin(), stereo.end(), std::int16_t{1});
        silent_engine->render_frames(*silent_mixer, stereo.data(), frames);
        const auto silent_st = chiptune_self_check_stats(stereo);
        rep.no_audio_silence_ok = !silent_st.nonzero &&
            silent_engine->live_chiptune_status().sync_tick_count == 0u &&
            !silent_engine->live_chiptune_owns_bgm();
    }

    rep.peak_pcm_abs = peak;
    rep.peak_limit_valid = peak > 0u && peak <= 32767u;
    std::uint64_t all = 0xCBF29CE484222325ULL;
    all = chiptune_self_check_fold(all, rep.stage_bgm_digest);
    all = chiptune_self_check_fold(all, rep.sfx_digest);
    all = chiptune_self_check_fold(all, rep.stinger_digest);
    all = chiptune_self_check_fold(all, rep.event_digest);
    all = chiptune_self_check_fold(all, rep.ducking_digest);
    all = chiptune_self_check_fold(all, rep.custom_pack_digest);
    rep.pcm_digest = all;
}

} // namespace detail

// Deterministic live chiptune verification across representative stage BGM, all
// SFX/stingers/cues, ducking + Replay Theater scrub, custom-pack fallback mask,
// default-on host routing and the --no-audio silence invariant. Runs twice and
// compares digests. Not a steady-path API (allocates its probes on the heap).
inline ClassicChiptuneSelfCheckReport run_classic_chiptune_self_check(std::size_t frames_per_scenario = 2048u) {
    const std::size_t frames = std::clamp<std::size_t>(frames_per_scenario, 256u, 44100u);
    ClassicChiptuneSelfCheckReport first{};
    ClassicChiptuneSelfCheckReport second{};
    detail::run_classic_chiptune_self_check_pass(frames, first);
    detail::run_classic_chiptune_self_check_pass(frames, second);
    first.deterministic_pcm_match = first.pcm_digest == second.pcm_digest &&
        first.peak_pcm_abs == second.peak_pcm_abs;
    first.all_checks_passed =
        first.deterministic_pcm_match && first.peak_limit_valid && first.stage_mapping_ok &&
        first.themes_rendered_nonzero == first.theme_count &&
        first.sfx_cues_nonzero == first.sfx_cue_count &&
        first.stingers_nonzero == first.stinger_count &&
        first.events_with_output == first.event_count &&
        first.ducking_ok && first.slow_mo_ok && first.pause_scrub_ok &&
        first.custom_pack_mask_ok && first.custom_pack_fallback_ok &&
        first.live_default_active_ok && first.no_audio_silence_ok;
    return first;
}

inline std::string format_classic_chiptune_self_check_json(const ClassicChiptuneSelfCheckReport& rep) {
    auto hex64 = [](std::uint64_t v) {
        static constexpr char kDigits[] = "0123456789abcdef";
        std::string s(16u, '0');
        for (std::size_t i = 0u; i < 16u; ++i) {
            s[15u - i] = kDigits[static_cast<std::size_t>((v >> (i * 4u)) & 0xFu)];
        }
        return s;
    };
    auto b = [](bool v) { return std::string(v ? "true" : "false"); };
    auto u = [](std::uint64_t v) { return std::to_string(v); };
    std::string out;
    out.reserve(1024u);
    out += "{\"schema\":\"" + rep.schema + "\"";
    out += ",\"sample_rate\":" + u(rep.sample_rate);
    out += ",\"frames_per_scenario\":" + u(rep.frames_per_scenario);
    out += ",\"stage_count\":" + u(rep.stage_count);
    out += ",\"stage_theme_valid_count\":" + u(rep.stage_theme_valid_count);
    out += ",\"theme_count\":" + u(rep.theme_count);
    out += ",\"themes_rendered_nonzero\":" + u(rep.themes_rendered_nonzero);
    out += ",\"sfx_cue_count\":" + u(rep.sfx_cue_count);
    out += ",\"sfx_cues_nonzero\":" + u(rep.sfx_cues_nonzero);
    out += ",\"stinger_count\":" + u(rep.stinger_count);
    out += ",\"stingers_nonzero\":" + u(rep.stingers_nonzero);
    out += ",\"event_count\":" + u(rep.event_count);
    out += ",\"events_with_output\":" + u(rep.events_with_output);
    out += ",\"custom_pack_track_mask\":" + u(rep.custom_pack_track_mask);
    out += ",\"stage_bgm_digest\":\"" + hex64(rep.stage_bgm_digest) + "\"";
    out += ",\"sfx_digest\":\"" + hex64(rep.sfx_digest) + "\"";
    out += ",\"stinger_digest\":\"" + hex64(rep.stinger_digest) + "\"";
    out += ",\"event_digest\":\"" + hex64(rep.event_digest) + "\"";
    out += ",\"ducking_digest\":\"" + hex64(rep.ducking_digest) + "\"";
    out += ",\"custom_pack_digest\":\"" + hex64(rep.custom_pack_digest) + "\"";
    out += ",\"pcm_digest\":\"" + hex64(rep.pcm_digest) + "\"";
    out += ",\"peak_pcm_abs\":" + u(rep.peak_pcm_abs);
    out += ",\"peak_limit_valid\":" + b(rep.peak_limit_valid);
    out += ",\"deterministic_pcm_match\":" + b(rep.deterministic_pcm_match);
    out += ",\"stage_mapping_ok\":" + b(rep.stage_mapping_ok);
    out += ",\"ducking_ok\":" + b(rep.ducking_ok);
    out += ",\"slow_mo_ok\":" + b(rep.slow_mo_ok);
    out += ",\"pause_scrub_ok\":" + b(rep.pause_scrub_ok);
    out += ",\"custom_pack_mask_ok\":" + b(rep.custom_pack_mask_ok);
    out += ",\"custom_pack_fallback_ok\":" + b(rep.custom_pack_fallback_ok);
    out += ",\"live_default_active_ok\":" + b(rep.live_default_active_ok);
    out += ",\"no_audio_silence_ok\":" + b(rep.no_audio_silence_ok);
    out += ",\"all_checks_passed\":" + b(rep.all_checks_passed);
    out += "}";
    return out;
}

} // namespace captain
