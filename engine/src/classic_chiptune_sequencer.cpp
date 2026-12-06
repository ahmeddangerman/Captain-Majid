#include "captain/classic_chiptune_sequencer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>

namespace captain {

namespace {

inline constexpr std::uint8_t kNoteRest = 0u;
inline constexpr std::uint8_t kNoteTie = 1u;
inline constexpr std::uint8_t kMidiMin = 24u; // C1
inline constexpr std::uint8_t kMidiMax = 107u; // B7

// Q4 fixed-point frequencies: round(440 * 2^((midi - 69) / 12) * 16) for MIDI 24..107.
inline constexpr std::array<std::uint32_t, 84> kMidiHzQ4 = {
    523u,   554u,   587u,   622u,   659u,   698u,   740u,   784u,   831u,   880u,   932u,   988u,
    1047u,  1109u,  1175u,  1245u,  1319u,  1397u,  1480u,  1568u,  1661u,  1760u,  1865u,  1976u,
    2093u,  2217u,  2349u,  2489u,  2637u,  2794u,  2960u,  3136u,  3322u,  3520u,  3729u,  3951u,
    4186u,  4435u,  4699u,  4978u,  5274u,  5588u,  5920u,  6272u,  6645u,  7040u,  7459u,  7902u,
    8372u,  8870u,  9397u,  9956u,  10548u, 11175u, 11840u, 12544u, 13290u, 14080u, 14917u, 15804u,
    16744u, 17740u, 18795u, 19912u, 21096u, 22351u, 23680u, 25088u, 26580u, 28160u, 29834u, 31609u,
    33488u, 35479u, 37589u, 39824u, 42192u, 44701u, 47359u, 50175u, 53159u, 56320u, 59669u, 63217u
};

// Zero-mean bipolar duty-cycle tables (8 steps per NES pulse period).
inline constexpr std::array<std::array<std::int8_t, 8>, 4> kPulseDutyBipolar = {{
    {-1,  7, -1, -1, -1, -1, -1, -1}, // 12.5%
    {-2,  6,  6, -2, -2, -2, -2, -2}, // 25%
    {-4,  4,  4,  4,  4, -4, -4, -4}, // 50%
    { 2, -6, -6,  2,  2,  2,  2,  2}  // 75%
}};

// Authentic NTSC NES noise period table (CPU cycles per LFSR shift).
inline constexpr std::array<std::uint16_t, 16> kNoisePeriods = {
    4u, 8u, 16u, 32u, 64u, 96u, 128u, 160u,
    202u, 254u, 380u, 508u, 762u, 1016u, 2034u, 4068u
};

// Q12 equal-power sin(i/64 * pi/2) * 4096 table for click-free integer crossfading.
inline constexpr std::array<std::uint16_t, 65> kEqualPowerSinQ12 = {
    0u,    101u,  201u,  301u,  401u,  501u,  601u,  700u,
    799u,  897u,  995u,  1092u, 1189u, 1285u, 1380u, 1474u,
    1567u, 1660u, 1751u, 1842u, 1931u, 2019u, 2106u, 2191u,
    2276u, 2359u, 2440u, 2520u, 2598u, 2675u, 2751u, 2824u,
    2896u, 2967u, 3035u, 3102u, 3166u, 3229u, 3290u, 3349u,
    3406u, 3461u, 3513u, 3564u, 3612u, 3659u, 3703u, 3745u,
    3784u, 3822u, 3857u, 3889u, 3920u, 3948u, 3973u, 3996u,
    4017u, 4036u, 4052u, 4065u, 4076u, 4085u, 4091u, 4095u,
    4096u
};

constexpr std::uint32_t midi_to_hz_q4(std::uint8_t midi) noexcept {
    if (midi < kMidiMin || midi > kMidiMax) {
        return 0u;
    }
    return kMidiHzQ4[static_cast<std::size_t>(midi - kMidiMin)];
}

constexpr std::uint32_t hz_q4_to_phase_inc(std::uint32_t hz_q4, std::uint32_t sample_rate) noexcept {
    if (hz_q4 == 0u || sample_rate == 0u) {
        return 0u;
    }
    return static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(hz_q4) << 28u) / static_cast<std::uint64_t>(sample_rate));
}

std::uint16_t equal_power_gain_q12(std::uint32_t pos, std::uint32_t total) noexcept {
    if (total == 0u || pos >= total) {
        return kClassicChiptuneUnityQ12;
    }
    // Map pos/total into [0..64] with 16-bit fractional interpolation.
    const std::uint64_t scaled = (static_cast<std::uint64_t>(pos) * 64ULL) << 16u;
    const std::uint64_t q16 = scaled / static_cast<std::uint64_t>(total);
    const std::size_t idx = static_cast<std::size_t>(q16 >> 16u);
    if (idx >= 64u) {
        return kEqualPowerSinQ12[64u];
    }
    const std::uint32_t frac = static_cast<std::uint32_t>(q16 & 0xFFFFu);
    const std::uint32_t a = kEqualPowerSinQ12[idx];
    const std::uint32_t b = kEqualPowerSinQ12[idx + 1u];
    return static_cast<std::uint16_t>(a + (((b - a) * frac) >> 16u));
}

struct ChiptuneStep {
    std::uint8_t p1_note;
    ChiptunePulseDuty p1_duty;
    std::uint8_t p1_vol;
    std::uint8_t p2_note;
    ChiptunePulseDuty p2_duty;
    std::uint8_t p2_vol;
    std::uint8_t tri_note;
    ChiptuneDrumKind drum;
};

struct ChiptuneThemeSpec {
    ClassicChiptuneTheme theme;
    std::string_view id;
    std::uint32_t samples_per_step_44100;
    std::uint16_t step_count;
    std::uint16_t loop_start_step;
    std::uint16_t p1_decay_q8;
    std::uint8_t p1_sustain;
    std::uint8_t p1_vibrato_q4;
    std::uint16_t p2_decay_q8;
    std::uint8_t p2_sustain;
    const ChiptuneStep* steps;
};

namespace notes {
inline constexpr std::uint8_t R_ = kNoteRest;
inline constexpr std::uint8_t T_ = kNoteTie;
inline constexpr std::uint8_t C2 = 36u, Cs2 = 37u, D2 = 38u, Ds2 = 39u, E2 = 40u, F2 = 41u;
inline constexpr std::uint8_t Fs2 = 42u, G2 = 43u, Gs2 = 44u, A2 = 45u, As2 = 46u, B2 = 47u;
inline constexpr std::uint8_t C3 = 48u, Cs3 = 49u, D3 = 50u, Ds3 = 51u, E3 = 52u, F3 = 53u;
inline constexpr std::uint8_t Fs3 = 54u, G3 = 55u, Gs3 = 56u, A3 = 57u, As3 = 58u, B3 = 59u;
inline constexpr std::uint8_t C4 = 60u, Cs4 = 61u, D4 = 62u, Ds4 = 63u, E4 = 64u, F4 = 65u;
inline constexpr std::uint8_t Fs4 = 66u, G4 = 67u, Gs4 = 68u, A4 = 69u, As4 = 70u, B4 = 71u;
inline constexpr std::uint8_t C5 = 72u, Cs5 = 73u, D5 = 74u, Ds5 = 75u, E5 = 76u, F5 = 77u;
inline constexpr std::uint8_t Fs5 = 78u, G5 = 79u, Gs5 = 80u, A5 = 81u, As5 = 82u, B5 = 83u;
inline constexpr std::uint8_t C6 = 84u, Cs6 = 85u, D6 = 86u;
} // namespace notes

constexpr std::array<ChiptuneStep, 64> make_pattern(
    const std::array<std::uint8_t, 64>& p1,
    ChiptunePulseDuty d1,
    std::uint8_t v1,
    const std::array<std::uint8_t, 64>& p2,
    ChiptunePulseDuty d2,
    std::uint8_t v2,
    const std::array<std::uint8_t, 64>& tri,
    const std::array<ChiptuneDrumKind, 64>& drm) noexcept {
    std::array<ChiptuneStep, 64> out{};
    for (std::size_t i = 0u; i < 64u; ++i) {
        out[i] = ChiptuneStep{p1[i], d1, v1, p2[i], d2, v2, tri[i], drm[i]};
    }
    return out;
}

using namespace notes;
constexpr auto D0 = ChiptuneDrumKind::none;
constexpr auto KK = ChiptuneDrumKind::kick;
constexpr auto SN = ChiptuneDrumKind::snare;
constexpr auto HC = ChiptuneDrumKind::hat_closed;
constexpr auto HO = ChiptuneDrumKind::hat_open;
constexpr auto CR = ChiptuneDrumKind::crash;
constexpr auto RM = ChiptuneDrumKind::rim;
constexpr auto MB = ChiptuneDrumKind::metal_buzz;
constexpr auto D12 = ChiptunePulseDuty::duty_12_5;
constexpr auto D25 = ChiptunePulseDuty::duty_25;
constexpr auto D50 = ChiptunePulseDuty::duty_50;
constexpr auto D75 = ChiptunePulseDuty::duty_75;

// 1. title_theme: Heroic 144 BPM E minor / G major opening stadium anthem (16-step intro + 48-step loop)
inline constexpr auto kStepsTitleTheme = make_pattern(
    {
        E4, G4, B4, E5, Fs5, G5, B5, R_, G5, Fs5, E5, D5, E5, T_, B4, R_,
        E5, T_, B4, D5, E5, T_, Fs5, G5, Fs5, T_, D5, B4, D5, T_, B4, R_,
        C5, T_, D5, E5, G5, T_, Fs5, E5, D5, T_, E5, Fs5, B4, T_, Fs5, R_,
        G5, T_, Fs5, E5, D5, T_, B4, G4, A4, T_, B4, C5, B4, T_, E5, R_
    },
    D50, 12u,
    {
        B3, E4, G4, B4, D5, E5, G5, R_, E5, D5, C5, B4, B4, T_, G4, R_,
        G4, B4, E5, B4, G4, B4, E5, B4, Fs4, A4, D5, A4, Fs4, A4, D5, A4,
        E4, G4, C5, G4, E4, G4, C5, G4, Fs4, B4, D5, B4, Fs4, B4, Ds5, B4,
        B4, E5, G5, E5, B4, D5, G5, D5, C5, E5, A5, E5, B4, Ds5, Fs5, Ds5
    },
    D25, 9u,
    {
        E3, R_, G3, R_, B3, R_, E3, B2, C3, R_, G2, R_, E3, B2, G2, B2,
        E3, E3, E4, E3, E3, E3, G3, B3, D3, D3, D4, D3, D3, D3, Fs3, A3,
        C3, C3, C4, C3, C3, C3, G2, C3, B2, B2, B3, B2, B2, Cs3, Ds3, B2,
        E3, E3, E4, E3, G2, G2, G3, G2, A2, A2, A3, A2, B2, B2, Fs3, B2
    },
    {
        CR, D0, HC, D0, SN, D0, HC, SN, KK, D0, HC, D0, SN, HC, SN, CR,
        KK, HC, HC, HC, SN, HC, HO, HC, KK, HC, HC, HC, SN, HC, SN, HC,
        KK, HC, HC, HC, SN, HC, HO, HC, SN, HC, HC, HC, SN, SN, SN, CR,
        CR, HC, HC, HC, SN, HC, HC, HC, KK, HC, HO, HC, SN, HC, SN, CR
    });

// 2. password_menu: Calm 108 BPM C major / A minor nostalgic tactical password groove
inline constexpr auto kStepsPasswordMenu = make_pattern(
    {
        E5, R_, G5, R_, A5, T_, G5, E5, D5, R_, E5, R_, C5, T_, A4, R_,
        F5, R_, E5, R_, D5, T_, C5, B4, C5, T_, D5, E5, D5, T_, G4, R_,
        A4, R_, C5, R_, E5, T_, D5, C5, B4, R_, C5, R_, D5, T_, B4, R_,
        C5, R_, E5, R_, G5, T_, E5, D5, C5, T_, B4, G4, C5, T_, R_, R_
    },
    D25, 10u,
    {
        C4, E4, G4, E4, C4, E4, A4, E4, B3, D4, G4, D4, A3, C4, E4, C4,
        A3, D4, F4, D4, G3, B3, D4, B3, C4, E4, G4, E4, B3, D4, G4, D4,
        A3, C4, E4, C4, A3, C4, F4, C4, G3, B3, D4, B3, G3, B3, E4, B3,
        C4, E4, G4, E4, G3, C4, E4, C4, F3, A3, D4, G3, C4, E4, G4, E4
    },
    D12, 7u,
    {
        C3, R_, G2, R_, A2, R_, E2, R_, G2, R_, B2, R_, A2, R_, E2, R_,
        F2, R_, C3, R_, G2, R_, D3, R_, C3, R_, G2, R_, G2, R_, B2, R_,
        A2, R_, E2, R_, F2, R_, C3, R_, G2, R_, D2, R_, E2, R_, Gs2, R_,
        A2, R_, E2, R_, C3, R_, G2, R_, F2, R_, G2, R_, C3, R_, G2, R_
    },
    {
        RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, RM,
        RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, D0,
        RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, RM,
        RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, RM, RM, D0, HC, D0
    });

// 3. sao_paulo_match: Sunny 154 BPM D minor / F major Brazilian club pace
inline constexpr auto kStepsSaoPauloMatch = make_pattern(
    {
        D5, F5, A5, R_, G5, F5, E5, D5, C5, E5, G5, R_, F5, E5, D5, C5,
        As4, D5, F5, R_, E5, D5, C5, As4, A4, Cs5, E5, G5, F5, E5, D5, R_,
        F5, T_, G5, A5, As5, T_, A5, G5, A5, T_, F5, D5, E5, T_, C5, A4,
        D5, E5, F5, G5, A5, T_, G5, F5, E5, D5, Cs5, E5, D5, T_, A4, R_
    },
    D50, 12u,
    {
        A4, D5, F5, D5, A4, D5, E5, A4, G4, C5, E5, C5, G4, C5, D5, G4,
        F4, As4, D5, As4, F4, As4, C5, G4, E4, A4, Cs5, A4, F4, A4, D5, A4,
        A4, C5, F5, C5, As4, D5, F5, D5, A4, D5, F5, D5, G4, C5, E5, C5,
        F4, As4, D5, As4, A4, D5, F5, D5, G4, A4, Cs5, A4, F4, A4, D5, A4
    },
    D25, 9u,
    {
        D3, D3, D4, D3, A2, A2, A3, A2, C3, C3, C4, C3, G2, G2, G3, G2,
        As2, As2, As3, As2, C3, C3, C4, C3, A2, A2, A3, E2, D3, D3, A2, D3,
        F3, F3, F4, F3, G3, G3, G4, G3, D3, D3, D4, D3, C3, C3, C4, C3,
        As2, As2, As3, As2, F2, F2, F3, F2, A2, A2, A3, E2, D3, A2, D3, A2
    },
    {
        KK, HC, SN, HC, KK, SN, HC, KK, KK, HC, SN, HC, KK, SN, HO, HC,
        KK, HC, SN, HC, KK, SN, HC, KK, SN, HC, SN, HC, CR, HC, SN, HC,
        KK, HC, SN, HC, KK, SN, HC, KK, KK, HC, SN, HC, KK, SN, HO, HC,
        KK, HC, SN, HC, KK, SN, HC, KK, SN, SN, CR, HC, SN, HC, SN, CR
    });

// 4. japan_youth_match: Spirited 160 BPM A minor tournament drive
inline constexpr auto kStepsJapanYouthMatch = make_pattern(
    {
        A4, C5, E5, A5, G5, E5, D5, E5, F5, T_, E5, D5, C5, T_, B4, R_,
        C5, D5, E5, G5, A5, T_, G5, E5, D5, E5, F5, D5, E5, T_, B4, R_,
        A5, T_, G5, F5, E5, T_, C5, A4, D5, E5, F5, G5, E5, T_, C5, A4,
        F5, G5, A5, B5, C6, T_, B5, A5, Gs5, E5, B4, D5, C5, T_, A4, R_
    },
    D50, 12u,
    {
        E4, A4, C5, A4, E4, G4, B4, G4, D4, F4, A4, F4, E4, A4, Gs4, E4,
        E4, G4, C5, G4, E4, A4, C5, A4, D4, F4, A4, F4, E4, Gs4, B4, Gs4,
        C5, E5, A5, E5, C5, E5, A4, E4, A4, D5, F5, D5, G4, C5, E5, C5,
        A4, D5, F5, D5, E5, A5, E5, C5, E4, Gs4, B4, Gs4, E4, A4, C5, A4
    },
    D12, 9u,
    {
        A2, A3, A2, A3, G2, G3, G2, G3, F2, F3, F2, F3, E2, E3, E2, Gs2,
        C3, C4, C3, C4, A2, A3, A2, A3, D3, D4, D3, D4, E2, E3, B2, Gs2,
        A2, A3, G2, G3, C3, C4, A2, A3, D3, D4, D3, D4, C3, C4, A2, A3,
        F2, F3, D2, D3, A2, A3, C3, A2, E2, E3, B2, Gs2, A2, E2, A2, E2
    },
    {
        CR, HC, SN, HC, KK, HC, SN, HC, KK, HC, SN, HO, SN, HC, SN, HC,
        KK, HC, SN, HC, KK, HC, SN, HC, KK, HC, SN, HC, SN, SN, CR, HC,
        KK, HC, SN, HC, KK, HC, SN, HC, KK, HC, SN, HO, KK, HC, SN, HC,
        KK, HC, SN, HC, CR, HC, SN, HC, SN, SN, SN, HC, SN, HC, CR, SN
    });

// 5. world_youth_match: Intense 172 BPM C# minor international stakes
inline constexpr auto kStepsWorldYouthMatch = make_pattern(
    {
        Cs5, Cs5, Gs5, Cs5, D5, D5, A5, D5, Cs5, Cs5, Gs5, E5, Ds5, D5, Cs5, B4,
        A4, T_, B4, Cs5, E5, T_, Ds5, Cs5, B4, T_, Cs5, Ds5, Gs5, T_, E5, R_,
        Fs5, T_, E5, Ds5, Cs5, T_, Gs4, Cs5, D5, T_, E5, Fs5, Gs5, T_, Ds5, R_,
        E5, Fs5, Gs5, A5, B5, T_, A5, Gs5, Fs5, E5, Ds5, Fs5, E5, T_, Cs5, R_
    },
    D12, 13u,
    {
        Gs4, E4, Cs5, E4, A4, Fs4, D5, Fs4, Gs4, E4, Cs5, Gs4, Fs4, A4, Gs4, Fs4,
        E4, A4, Cs5, A4, E4, Gs4, Cs5, Gs4, Ds4, Fs4, B4, Fs4, E4, Gs4, B4, Gs4,
        A4, Cs5, Fs5, Cs5, Gs4, Cs5, E5, Cs5, Fs4, A4, D5, A4, Gs4, B4, Ds5, B4,
        Gs4, B4, E5, B4, Gs4, B4, E5, B4, A4, Cs5, Ds5, B4, Gs4, Cs5, E5, Cs5
    },
    D25, 9u,
    {
        Cs3, Cs3, Cs4, Cs3, D3, D3, D4, D3, Cs3, Cs3, Cs4, Cs3, B2, A2, Gs2, Fs2,
        A2, A3, A2, A3, Gs2, Gs3, Gs2, Gs3, B2, B3, B2, B3, E2, E3, Gs2, B2,
        Fs2, Fs3, Fs2, Fs3, Cs3, Cs4, Cs3, Cs4, D3, D4, D3, D4, Gs2, Gs3, Ds3, Gs2,
        E2, E3, E2, E3, Gs2, Gs3, Gs2, Gs3, A2, B2, B2, Gs2, Cs3, Gs2, Cs3, Gs2
    },
    {
        KK, SN, HC, SN, KK, SN, HO, SN, KK, SN, HC, SN, SN, SN, SN, CR,
        KK, HC, SN, HC, KK, HC, SN, HC, KK, HC, SN, HC, SN, SN, CR, SN,
        KK, SN, HC, SN, KK, SN, HO, SN, KK, SN, HC, SN, SN, MB, SN, CR,
        KK, HC, SN, HC, CR, HC, SN, HC, KK, SN, SN, SN, CR, HC, SN, SN
    });

// 6. brazil_final_match: Epic 184 BPM B minor / D major final championship showdown
inline constexpr auto kStepsBrazilFinalMatch = make_pattern(
    {
        B4, D5, Fs5, B5, As5, B5, D6, R_, Cs6, B5, A5, G5, Fs5, G5, A5, Fs5,
        G5, T_, Fs5, E5, D5, T_, E5, Fs5, G5, A5, B5, G5, Fs5, T_, Cs5, R_,
        B5, T_, A5, G5, Fs5, T_, D5, B4, E5, Fs5, G5, A5, B5, T_, Fs5, R_,
        G5, A5, B5, Cs6, D6, T_, Cs6, B5, A5, G5, Fs5, As5, B5, T_, Fs5, R_
    },
    D50, 13u,
    {
        Fs4, B4, D5, Fs5, E5, Fs5, B5, R_, A5, G5, Fs5, E5, D5, E5, Fs5, D5,
        E4, G4, B4, G4, D4, Fs4, A4, Fs4, E4, G4, B4, E5, Cs5, Fs4, As4, Fs4,
        D5, Fs5, B5, Fs5, D5, Fs5, B4, Fs4, G4, B4, E5, B4, D5, Fs5, B5, Fs5,
        E4, G4, B4, G4, Fs4, B4, D5, B4, E4, G4, Cs5, Fs4, D5, Fs4, B4, Fs4
    },
    D25, 10u,
    {
        B2, B3, B2, B3, G2, G3, G2, G3, A2, A3, A2, A3, D3, D4, D3, A2,
        E2, E3, E2, E3, D2, D3, D2, D3, E2, E3, G2, E2, Fs2, Fs3, Cs3, Fs2,
        B2, B3, B2, B3, D3, D4, B2, Fs2, E2, E3, G2, E2, B2, B3, Fs3, B2,
        G2, G3, E2, E3, B2, B3, G2, B2, E2, E3, Fs2, Fs3, B2, Fs2, B2, Fs2
    },
    {
        CR, SN, MB, SN, CR, SN, MB, CR, KK, SN, MB, SN, CR, SN, SN, CR,
        CR, HC, SN, MB, KK, HC, SN, HC, KK, HC, SN, MB, SN, HC, SN, SN,
        KK, HC, SN, MB, KK, HC, SN, HC, KK, HC, SN, MB, SN, SN, CR, SN,
        CR, HC, SN, MB, CR, HC, SN, HC, KK, SN, SN, MB, CR, SN, SN, CR
    });

// 7. rival_duel_tension: Urgent 168 BPM F# minor 1-on-1 duel ostinato
inline constexpr auto kStepsRivalDuelTension = make_pattern(
    {
        Fs4, R_, Fs4, G4, Fs4, R_, A4, Fs4, G4, R_, Fs4, E4, Fs4, R_, Cs5, R_,
        D5, R_, Cs5, B4, Cs5, R_, A4, Fs4, G4, A4, B4, G4, Fs4, R_, Cs5, R_,
        Fs5, R_, E5, D5, Cs5, R_, B4, A4, B4, Cs5, D5, B4, Cs5, R_, Gs4, R_,
        A4, B4, Cs5, D5, E5, R_, D5, Cs5, B4, A4, Gs4, B4, Fs4, T_, R_, R_
    },
    D12, 12u,
    {
        Cs4, Fs4, A4, Fs4, Cs4, Fs4, A4, Fs4, D4, G4, B4, G4, Cs4, Fs4, A4, Fs4,
        D4, Fs4, B4, Fs4, Cs4, Fs4, A4, Fs4, B3, E4, G4, E4, Cs4, Fs4, As4, Fs4,
        Fs4, A4, Cs5, A4, E4, A4, Cs5, A4, D4, G4, B4, G4, Cs4, F4, Gs4, F4,
        Cs4, Fs4, A4, Fs4, E4, Gs4, B4, Gs4, D4, Fs4, Cs4, F4, Cs4, Fs4, A4, Fs4
    },
    D75, 9u,
    {
        Fs2, Fs2, Fs3, Fs2, Fs2, Fs2, Fs3, Fs2, G2, G2, G3, G2, Fs2, Fs2, Cs3, Fs2,
        B2, B2, B3, B2, A2, A2, A3, A2, G2, G2, G3, G2, Fs2, Fs2, Cs3, Fs2,
        Fs2, Fs3, E2, E3, A2, A3, A2, A3, G2, G3, G2, G3, Cs3, Cs4, Gs2, Cs3,
        Fs2, Fs3, Fs2, Fs3, E2, E3, E2, E3, D2, B2, Cs3, Cs2, Fs2, Cs2, Fs2, Cs2
    },
    {
        KK, RM, SN, RM, KK, RM, SN, HC, KK, RM, SN, RM, SN, SN, CR, HC,
        KK, HC, SN, HC, KK, HC, SN, RM, KK, HC, SN, HC, SN, RM, SN, CR,
        KK, RM, SN, RM, KK, RM, SN, HC, KK, RM, SN, RM, SN, SN, CR, HC,
        KK, HC, SN, HC, KK, HC, SN, HC, SN, SN, SN, RM, CR, HC, SN, RM
    });

// 8. special_shot_climax: Explosive 196 BPM G minor / Bb major overdrive shot
inline constexpr auto kStepsSpecialShotClimax = make_pattern(
    {
        G4, As4, D5, G5, A5, As5, D6, R_, C6, As5, A5, G5, Fs5, G5, A5, D5,
        G5, T_, D5, F5, G5, T_, A5, As5, A5, T_, F5, D5, F5, T_, D5, R_,
        Ds5, T_, F5, G5, As5, T_, A5, G5, F5, T_, G5, A5, D5, T_, A5, R_,
        As5, C6, D6, C6, As5, A5, G5, Fs5, G5, As5, D6, C6, As5, A5, G5, R_
    },
    D50, 14u,
    {
        D4, G4, As4, D5, F5, G5, As5, R_, G5, F5, Ds5, D5, Cs5, D5, Fs5, A4,
        As4, D5, G5, D5, As4, D5, G5, D5, A4, D5, F5, D5, A4, D5, F5, D5,
        G4, As4, Ds5, As4, G4, As4, Ds5, As4, A4, D5, F5, D5, A4, D5, Fs5, D5,
        G4, As4, D5, As4, A4, D5, Fs5, D5, G4, As4, D5, G5, D5, Fs5, G5, D5
    },
    D25, 10u,
    {
        G2, G2, As2, As2, D3, D3, G3, G2, Ds3, Ds3, D3, D3, C3, C3, D3, A2,
        G2, G3, G2, G3, G2, G3, As2, D3, F2, F3, F2, F3, D2, D3, A2, D3,
        Ds2, Ds3, Ds2, Ds3, G2, G3, Ds2, G2, D2, D3, D2, D3, D2, Fs2, A2, D3,
        G2, G3, As2, G2, D3, D2, A2, D3, G2, G3, D3, As2, G2, D2, G2, D2
    },
    {
        CR, SN, MB, SN, CR, SN, MB, CR, KK, SN, MB, SN, CR, SN, SN, CR,
        CR, HC, SN, MB, KK, HC, SN, HC, KK, HC, SN, MB, SN, HC, SN, SN,
        KK, HC, SN, MB, KK, HC, SN, HC, KK, HC, SN, MB, SN, SN, CR, SN,
        CR, SN, MB, SN, CR, SN, MB, SN, CR, SN, SN, MB, CR, SN, SN, CR
    });

// 9. halftime_tactics: Warm 114 BPM F major locker-room strategy groove
inline constexpr auto kStepsHalftimeTactics = make_pattern(
    {
        F4, T_, A4, T_, C5, T_, A4, R_, A4, T_, G4, F4, G4, T_, A4, R_,
        As4, T_, A4, G4, A4, T_, F4, R_, D5, T_, C5, As4, C5, T_, A4, R_,
        G4, T_, A4, As4, C5, T_, A4, F4, D5, T_, C5, As4, A4, T_, G4, R_,
        F4, G4, A4, As4, C5, T_, A4, G4, F4, T_, E4, G4, F4, T_, R_, R_
    },
    D50, 10u,
    {
        C4, F4, A4, F4, C4, F4, A4, F4, C4, F4, A4, F4, C4, E4, G4, E4,
        D4, F4, As4, F4, C4, F4, A4, F4, F4, As4, D5, As4, F4, A4, C5, A4,
        E4, G4, C5, G4, F4, A4, C5, A4, D4, F4, As4, F4, C4, E4, G4, E4,
        A3, D4, F4, D4, C4, F4, A4, F4, C4, E4, G4, E4, A3, C4, F4, C4
    },
    D25, 7u,
    {
        F3, R_, C3, R_, F3, R_, A3, R_, F3, R_, C3, R_, C3, R_, G2, R_,
        As2, R_, F2, R_, F3, R_, C3, R_, As2, R_, F3, R_, A2, R_, F3, R_,
        C3, R_, G2, R_, F3, R_, C3, R_, As2, R_, F2, R_, C3, R_, G2, R_,
        D3, R_, A2, R_, C3, R_, G2, R_, C3, R_, G2, R_, F3, R_, C3, R_
    },
    {
        RM, D0, HC, D0, RM, D0, HC, D0, KK, D0, HC, D0, RM, D0, HC, D0,
        KK, D0, HC, D0, RM, D0, HC, D0, KK, D0, HC, D0, RM, D0, HC, D0,
        KK, D0, HC, D0, RM, D0, HC, D0, KK, D0, HC, D0, SN, D0, RM, HC,
        KK, D0, HC, D0, RM, D0, HC, D0, SN, D0, RM, HC, KK, D0, HC, D0
    });

// 10. victory_fanfare: Triumphant 148 BPM G major championship celebration (16-step intro + 48-step loop)
inline constexpr auto kStepsVictoryFanfare = make_pattern(
    {
        G4, T_, B4, T_, D5, T_, G5, T_, Fs5, G5, A5, T_, B5, T_, D5, R_,
        G5, T_, Fs5, E5, D5, T_, B4, D5, E5, T_, Fs5, G5, Fs5, T_, D5, R_,
        G5, T_, A5, B5, C6, T_, B5, A5, G5, T_, Fs5, E5, D5, T_, A5, R_,
        B5, T_, A5, G5, Fs5, T_, D5, B4, C5, D5, E5, Fs5, G5, T_, D5, R_
    },
    D50, 13u,
    {
        D4, T_, G4, T_, B4, T_, D5, T_, D5, E5, Fs5, T_, G5, T_, B4, R_,
        B4, D5, G5, D5, B4, D5, G5, D5, C5, E5, G5, E5, A4, D5, Fs5, D5,
        B4, D5, G5, D5, E5, G5, C5, G4, B4, D5, G5, D5, A4, D5, Fs5, D5,
        D5, G5, B5, G5, A4, D5, Fs5, D5, G4, C5, E5, D5, B4, D5, G5, D5
    },
    D25, 10u,
    {
        G2, G2, D3, T_, G2, G2, B2, T_, D3, D3, Fs3, D3, G3, T_, D3, G2,
        G3, R_, G3, D3, G3, R_, B2, D3, C3, R_, C3, G2, D3, R_, D3, A2,
        G3, R_, G3, D3, C3, R_, G2, C3, G3, R_, D3, B2, D3, R_, A2, D3,
        G3, R_, G3, D3, D3, R_, A2, D3, C3, D3, E3, D3, G3, D3, G2, D3
    },
    {
        CR, D0, HC, D0, CR, D0, HC, D0, SN, SN, HC, SN, CR, HC, SN, CR,
        CR, HC, HC, HC, SN, HC, HO, HC, KK, HC, HC, HC, SN, HC, SN, HC,
        CR, HC, HC, HC, SN, HC, HO, HC, KK, HC, HC, HC, SN, HC, SN, CR,
        CR, HC, SN, HC, KK, HC, SN, HC, SN, SN, SN, HC, CR, HC, SN, CR
    });

// 11. defeat_reflect: Melancholic 96 BPM D minor post-match reflection
inline constexpr auto kStepsDefeatReflect = make_pattern(
    {
        A4, T_, G4, T_, F4, T_, E4, R_, F4, T_, E4, D4, E4, T_, C4, R_,
        D4, T_, C4, As3, A3, T_, E4, R_, F4, T_, G4, A4, E4, T_, R_, R_,
        As4, T_, A4, G4, A4, T_, F4, R_, G4, T_, F4, E4, F4, T_, D4, R_,
        E4, T_, F4, G4, A4, T_, E4, Cs4, D4, T_, A3, R_, D4, T_, R_, R_
    },
    D50, 9u,
    {
        D4, T_, C4, T_, D4, T_, Cs4, R_, A3, D4, F4, D4, G3, C4, E4, C4,
        F3, As3, D4, As3, E3, A3, Cs4, A3, A3, D4, F4, D4, A3, Cs4, E4, Cs4,
        D4, F4, As4, F4, C4, F4, A4, F4, As3, D4, G4, D4, A3, D4, F4, D4,
        G3, C4, E4, C4, A3, Cs4, E4, Cs4, F3, A3, D4, A3, F3, A3, D4, A3
    },
    D12, 6u,
    {
        D3, R_, C3, R_, As2, R_, A2, R_, D3, R_, A2, R_, C3, R_, G2, R_,
        As2, R_, F2, R_, A2, R_, E2, R_, D3, R_, A2, R_, A2, R_, E2, R_,
        G2, R_, D3, R_, F2, R_, C3, R_, G2, R_, D2, R_, D3, R_, A2, R_,
        C3, R_, G2, R_, A2, R_, E2, R_, D3, R_, A2, R_, D2, R_, A2, R_
    },
    {
        RM, D0, D0, D0, RM, D0, SN, D0, RM, D0, D0, D0, RM, D0, D0, D0,
        RM, D0, D0, D0, RM, D0, HC, D0, RM, D0, D0, D0, RM, D0, HC, D0,
        RM, D0, D0, D0, RM, D0, D0, D0, RM, D0, D0, D0, RM, D0, HC, D0,
        RM, D0, D0, D0, RM, D0, SN, D0, RM, D0, D0, D0, RM, D0, HC, D0
    });

// 12. penalty_shootout: Suspenseful 132 BPM E minor heartbeat shootout tension
inline constexpr auto kStepsPenaltyShootout = make_pattern(
    {
        E4, R_, R_, E4, R_, R_, G4, R_, E4, R_, G4, R_, Fs4, R_, B4, R_,
        C5, R_, B4, A4, B4, T_, Ds5, R_, E5, R_, R_, D5, R_, R_, C5, R_,
        B4, R_, C5, D5, B4, T_, Fs4, R_, G4, R_, A4, R_, B4, R_, C5, R_,
        Ds5, R_, E5, R_, Fs5, T_, B4, R_, E4, R_, R_, B4, R_, R_, E5, R_
    },
    D25, 11u,
    {
        B3, R_, R_, B3, R_, R_, E4, R_, B3, E4, B3, E4, B3, Ds4, B3, Ds4,
        C4, E4, C4, E4, B3, Ds4, Fs4, Ds4, B3, E4, G4, E4, A3, D4, F4, D4,
        G3, B3, D4, B3, Fs3, B3, Ds4, B3, B3, E4, C4, E4, B3, Ds4, C4, E4,
        B3, Ds4, B3, E4, B3, Ds4, Fs4, Ds4, B3, R_, R_, E4, R_, R_, B4, R_
    },
    D12, 7u,
    {
        E2, R_, E2, R_, E2, R_, B2, R_, E2, E2, E3, E2, B2, B2, B3, B2,
        C3, C3, C4, C3, B2, B2, Fs2, B2, E2, E2, E3, E2, D2, D2, D3, D2,
        G2, G2, G3, G2, B2, B2, Fs2, B2, E2, E2, A2, A2, G2, G2, C3, C3,
        B2, B2, E2, E2, B2, B2, Fs2, B2, E2, R_, E2, R_, B2, R_, E2, R_
    },
    {
        KK, D0, D0, KK, D0, D0, SN, D0, KK, HC, KK, HC, SN, HC, KK, HC,
        KK, HC, KK, HC, SN, HC, SN, RM, KK, HC, KK, HC, SN, HC, KK, HC,
        KK, HC, KK, HC, SN, HC, SN, RM, KK, HC, KK, HC, SN, HC, KK, HC,
        SN, HC, KK, HC, SN, SN, CR, HC, KK, D0, D0, KK, D0, D0, SN, D0
    });

inline constexpr std::array<ChiptuneThemeSpec, kClassicChiptuneThemeCount> kThemeSpecs = {{
    {ClassicChiptuneTheme::title_theme,         "title_theme",         4593u, 64u, 16u, 44u, 5u, 2u, 64u, 2u, kStepsTitleTheme.data()},
    {ClassicChiptuneTheme::password_menu,       "password_menu",       6125u, 64u,  0u, 36u, 4u, 1u, 52u, 2u, kStepsPasswordMenu.data()},
    {ClassicChiptuneTheme::sao_paulo_match,     "sao_paulo_match",     4295u, 64u,  0u, 44u, 5u, 2u, 68u, 2u, kStepsSaoPauloMatch.data()},
    {ClassicChiptuneTheme::japan_youth_match,   "japan_youth_match",   4134u, 64u,  0u, 44u, 5u, 2u, 68u, 2u, kStepsJapanYouthMatch.data()},
    {ClassicChiptuneTheme::world_youth_match,   "world_youth_match",   3845u, 64u,  0u, 48u, 4u, 2u, 68u, 2u, kStepsWorldYouthMatch.data()},
    {ClassicChiptuneTheme::brazil_final_match,  "brazil_final_match",  3595u, 64u,  0u, 44u, 5u, 3u, 64u, 2u, kStepsBrazilFinalMatch.data()},
    {ClassicChiptuneTheme::rival_duel_tension,  "rival_duel_tension",  3937u, 64u,  0u, 56u, 3u, 2u, 72u, 2u, kStepsRivalDuelTension.data()},
    {ClassicChiptuneTheme::special_shot_climax, "special_shot_climax", 3375u, 64u,  0u, 44u, 5u, 3u, 64u, 2u, kStepsSpecialShotClimax.data()},
    {ClassicChiptuneTheme::halftime_tactics,    "halftime_tactics",    5802u, 64u,  0u, 32u, 5u, 2u, 56u, 2u, kStepsHalftimeTactics.data()},
    {ClassicChiptuneTheme::victory_fanfare,     "victory_fanfare",     4469u, 64u, 16u, 40u, 5u, 2u, 60u, 3u, kStepsVictoryFanfare.data()},
    {ClassicChiptuneTheme::defeat_reflect,      "defeat_reflect",      6890u, 64u,  0u, 28u, 4u, 1u, 44u, 2u, kStepsDefeatReflect.data()},
    {ClassicChiptuneTheme::penalty_shootout,    "penalty_shootout",    5011u, 64u,  0u, 56u, 3u, 2u, 72u, 2u, kStepsPenaltyShootout.data()}
}};

inline constexpr std::array<ClassicChiptuneTheme, kClassicChiptuneThemeCount> kAllThemes = {{
    ClassicChiptuneTheme::title_theme,
    ClassicChiptuneTheme::password_menu,
    ClassicChiptuneTheme::sao_paulo_match,
    ClassicChiptuneTheme::japan_youth_match,
    ClassicChiptuneTheme::world_youth_match,
    ClassicChiptuneTheme::brazil_final_match,
    ClassicChiptuneTheme::rival_duel_tension,
    ClassicChiptuneTheme::special_shot_climax,
    ClassicChiptuneTheme::halftime_tactics,
    ClassicChiptuneTheme::victory_fanfare,
    ClassicChiptuneTheme::defeat_reflect,
    ClassicChiptuneTheme::penalty_shootout
}};

const ChiptuneThemeSpec& spec_for(ClassicChiptuneTheme theme) noexcept {
    const std::size_t idx = static_cast<std::size_t>(theme);
    if (idx < kThemeSpecs.size()) {
        return kThemeSpecs[idx];
    }
    return kThemeSpecs[0u];
}

std::uint32_t scaled_samples_per_step(std::uint32_t sps_44100, std::uint32_t sample_rate) noexcept {
    if (sample_rate == kClassicChiptuneSampleRate) {
        return sps_44100;
    }
    return static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(sps_44100) * static_cast<std::uint64_t>(sample_rate)) /
        static_cast<std::uint64_t>(kClassicChiptuneSampleRate));
}

std::uint32_t effective_samples_per_step(
    std::uint32_t sps_44100,
    std::uint32_t sample_rate,
    std::uint16_t tempo_scale_q12) noexcept {
    const std::uint32_t base = scaled_samples_per_step(sps_44100, sample_rate);
    if (tempo_scale_q12 == kClassicChiptuneUnityQ12 || tempo_scale_q12 == 0u) {
        return base;
    }
    const std::uint64_t modulated =
        (static_cast<std::uint64_t>(base) * static_cast<std::uint64_t>(kClassicChiptuneUnityQ12)) /
        static_cast<std::uint64_t>(tempo_scale_q12);
    return static_cast<std::uint32_t>(std::max<std::uint64_t>(1ULL, modulated));
}

void trigger_pulse(
    detail::PulseChannelState& osc,
    std::uint8_t note,
    ChiptunePulseDuty duty,
    std::uint8_t vol,
    std::uint16_t decay_q8,
    std::uint8_t sustain,
    std::uint8_t vibrato_q4,
    std::uint32_t sample_rate) noexcept {
    if (note == kNoteTie) {
        return;
    }
    if (note == kNoteRest || vol == 0u) {
        osc.active = false;
        osc.vol_q8 = 0u;
        return;
    }
    const std::uint32_t hz_q4 = midi_to_hz_q4(note);
    if (hz_q4 == 0u) {
        osc.active = false;
        osc.vol_q8 = 0u;
        return;
    }
    osc.active = true;
    osc.duty = duty;
    osc.freq_q4 = hz_q4;
    osc.phase_inc = hz_q4_to_phase_inc(hz_q4, sample_rate);
    osc.vol_q8 = static_cast<std::uint16_t>(std::min<std::uint8_t>(vol, 15u)) * 256u;
    osc.decay_q8 = decay_q8;
    osc.sustain_q8 = static_cast<std::uint16_t>(std::min<std::uint8_t>(sustain, 15u)) * 256u;
    osc.sweep_q4 = 0;
    osc.vibrato_q4 = vibrato_q4;
    osc.vibrato_phase = 0u;
}

void trigger_triangle(
    detail::TriangleChannelState& tri,
    std::uint8_t note,
    std::uint32_t sample_rate) noexcept {
    if (note == kNoteTie) {
        return;
    }
    if (note == kNoteRest) {
        tri.gated = false;
        return;
    }
    const std::uint32_t hz_q4 = midi_to_hz_q4(note);
    if (hz_q4 == 0u) {
        tri.gated = false;
        return;
    }
    tri.gated = true;
    tri.freq_q4 = hz_q4;
    tri.phase_inc = hz_q4_to_phase_inc(hz_q4, sample_rate);
}

void trigger_drum(detail::NoiseChannelState& noise, ChiptuneDrumKind drum) noexcept {
    if (drum == ChiptuneDrumKind::none) {
        return;
    }
    noise.active = true;
    if (noise.lfsr == 0u) {
        noise.lfsr = 1u;
    }
    switch (drum) {
    case ChiptuneDrumKind::kick:
        noise.short_mode = false;
        noise.period_index = 11u;
        noise.vol_q8 = 11u * 256u;
        noise.decay_q8 = 260u;
        noise.sustain_q8 = 0u;
        break;
    case ChiptuneDrumKind::snare:
        noise.short_mode = false;
        noise.period_index = 7u;
        noise.vol_q8 = 12u * 256u;
        noise.decay_q8 = 175u;
        noise.sustain_q8 = 0u;
        break;
    case ChiptuneDrumKind::hat_closed:
        noise.short_mode = false;
        noise.period_index = 3u;
        noise.vol_q8 = 7u * 256u;
        noise.decay_q8 = 280u;
        noise.sustain_q8 = 0u;
        break;
    case ChiptuneDrumKind::hat_open:
        noise.short_mode = false;
        noise.period_index = 4u;
        noise.vol_q8 = 9u * 256u;
        noise.decay_q8 = 96u;
        noise.sustain_q8 = 0u;
        break;
    case ChiptuneDrumKind::crash:
        noise.short_mode = false;
        noise.period_index = 6u;
        noise.vol_q8 = 13u * 256u;
        noise.decay_q8 = 56u;
        noise.sustain_q8 = 0u;
        break;
    case ChiptuneDrumKind::rim:
        noise.short_mode = true;
        noise.period_index = 5u;
        noise.vol_q8 = 8u * 256u;
        noise.decay_q8 = 320u;
        noise.sustain_q8 = 0u;
        break;
    case ChiptuneDrumKind::metal_buzz:
        noise.short_mode = true;
        noise.period_index = 4u;
        noise.vol_q8 = 10u * 256u;
        noise.decay_q8 = 190u;
        noise.sustain_q8 = 0u;
        break;
    case ChiptuneDrumKind::none:
    default:
        noise.active = false;
        noise.vol_q8 = 0u;
        break;
    }
}

void tick_pulse_240hz(detail::PulseChannelState& osc, std::uint32_t sample_rate) noexcept {
    if (!osc.active) {
        return;
    }
    if (osc.decay_q8 > 0u && osc.vol_q8 > osc.sustain_q8) {
        const std::uint16_t diff = static_cast<std::uint16_t>(osc.vol_q8 - osc.sustain_q8);
        osc.vol_q8 = static_cast<std::uint16_t>(osc.vol_q8 - std::min(diff, osc.decay_q8));
    }
    std::int32_t eff_freq = static_cast<std::int32_t>(osc.freq_q4);
    if (osc.vibrato_q4 > 0u) {
        static constexpr std::array<std::int8_t, 8> kVib = {0, 1, 2, 1, 0, -1, -2, -1};
        osc.vibrato_phase = static_cast<std::uint8_t>((osc.vibrato_phase + 1u) & 7u);
        eff_freq += static_cast<std::int32_t>(kVib[osc.vibrato_phase]) *
                    static_cast<std::int32_t>(osc.vibrato_q4);
        if (eff_freq < 320) {
            eff_freq = 320;
        }
    }
    osc.phase_inc = hz_q4_to_phase_inc(static_cast<std::uint32_t>(eff_freq), sample_rate);
}

void tick_noise_240hz(detail::NoiseChannelState& noise) noexcept {
    if (!noise.active) {
        return;
    }
    if (noise.decay_q8 > 0u && noise.vol_q8 > noise.sustain_q8) {
        const std::uint16_t diff = static_cast<std::uint16_t>(noise.vol_q8 - noise.sustain_q8);
        noise.vol_q8 = static_cast<std::uint16_t>(noise.vol_q8 - std::min(diff, noise.decay_q8));
    }
    if (noise.vol_q8 < 128u && noise.sustain_q8 == 0u) {
        noise.active = false;
    }
}

std::int32_t step_pulse_sample(detail::PulseChannelState& osc) noexcept {
    if (!osc.active || osc.vol_q8 < 128u || osc.phase_inc == 0u) {
        return 0;
    }
    osc.phase += osc.phase_inc;
    const std::size_t duty_idx = static_cast<std::size_t>(osc.duty) & 3u;
    const std::size_t step_idx = static_cast<std::size_t>(osc.phase >> 29u) & 7u;
    const std::int32_t env = static_cast<std::int32_t>((osc.vol_q8 + 128u) >> 8u);
    return static_cast<std::int32_t>(kPulseDutyBipolar[duty_idx][step_idx]) * env * 44;
}

std::int32_t step_triangle_sample(detail::TriangleChannelState& tri) noexcept {
    if (tri.gated && tri.freq_q4 > 0u) {
        tri.declick_q8 = static_cast<std::uint16_t>(
            std::min<std::uint16_t>(256u, static_cast<std::uint16_t>(tri.declick_q8 + 8u)));
    } else if (tri.declick_q8 > 0u) {
        tri.declick_q8 = static_cast<std::uint16_t>(tri.declick_q8 >= 8u ? tri.declick_q8 - 8u : 0u);
    }
    if (tri.declick_q8 == 0u || tri.phase_inc == 0u) {
        return 0;
    }
    tri.phase += tri.phase_inc;
    const std::uint32_t idx = (tri.phase >> 27u) & 31u;
    const std::int32_t wave = (idx < 16u)
        ? (static_cast<std::int32_t>(idx) * 2 - 15)
        : (static_cast<std::int32_t>(31u - idx) * 2 - 15);
    return (wave * static_cast<std::int32_t>(tri.declick_q8) * 320) >> 8;
}

std::int32_t step_noise_sample(detail::NoiseChannelState& noise, std::uint32_t sample_rate) noexcept {
    if (!noise.active || noise.vol_q8 < 128u || sample_rate == 0u) {
        return 0;
    }
    const std::uint32_t period = static_cast<std::uint32_t>(kNoisePeriods[noise.period_index & 15u]);
    const std::uint32_t threshold = sample_rate * period;
    noise.cycle_accum += 1789773u;
    std::uint32_t clocks = 0u;
    while (noise.cycle_accum >= threshold && clocks < 16u) {
        noise.cycle_accum -= threshold;
        ++clocks;
        const std::uint16_t tap = noise.short_mode
            ? static_cast<std::uint16_t>((noise.lfsr >> 6u) & 1u)
            : static_cast<std::uint16_t>((noise.lfsr >> 1u) & 1u);
        const std::uint16_t fb = static_cast<std::uint16_t>((noise.lfsr & 1u) ^ tap);
        noise.lfsr = static_cast<std::uint16_t>((noise.lfsr >> 1u) | (fb << 14u));
        if (noise.lfsr == 0u) {
            noise.lfsr = 1u;
        }
    }
    if (noise.cycle_accum >= threshold) {
        noise.cycle_accum %= threshold;
    }
    const std::int32_t env = static_cast<std::int32_t>((noise.vol_q8 + 128u) >> 8u);
    return ((noise.lfsr & 1u) == 0u ? 1 : -1) * env * 220;
}

void trigger_deck_step(
    detail::SequencerDeck& deck,
    const ChiptuneThemeSpec& spec,
    std::uint32_t sample_rate) noexcept {
    if (spec.steps == nullptr || deck.step_index >= spec.step_count) {
        return;
    }
    const ChiptuneStep& st = spec.steps[deck.step_index];
    trigger_pulse(deck.p1, st.p1_note, st.p1_duty, st.p1_vol,
                  spec.p1_decay_q8, spec.p1_sustain, spec.p1_vibrato_q4, sample_rate);
    trigger_pulse(deck.p2, st.p2_note, st.p2_duty, st.p2_vol,
                  spec.p2_decay_q8, spec.p2_sustain, 0u, sample_rate);
    trigger_triangle(deck.tri, st.tri_note, sample_rate);
    trigger_drum(deck.noise, st.drum);
}

void init_deck_for_theme(
    detail::SequencerDeck& deck,
    ClassicChiptuneTheme theme,
    std::uint32_t sample_rate,
    std::uint16_t tempo_scale_q12) noexcept {
    const ChiptuneThemeSpec& spec = spec_for(theme);
    deck = detail::SequencerDeck{};
    deck.active = true;
    deck.theme = spec.theme;
    deck.samples_per_step = effective_samples_per_step(spec.samples_per_step_44100, sample_rate, tempo_scale_q12);
    deck.step_count = spec.step_count;
    deck.loop_start_step = std::min<std::uint16_t>(spec.loop_start_step,
                                                    spec.step_count > 0u ? static_cast<std::uint16_t>(spec.step_count - 1u) : 0u);
    deck.noise.lfsr = 1u;
    trigger_deck_step(deck, spec, sample_rate);
}

std::uint16_t float_to_q12(float value) noexcept {
    if (!(value == value)) {
        return kClassicChiptuneUnityQ12;
    }
    if (value <= 0.0f) {
        return 0u;
    }
    if (value >= 1.0f) {
        return kClassicChiptuneUnityQ12;
    }
    const float scaled = value * static_cast<float>(kClassicChiptuneUnityQ12) + 0.5f;
    const std::int32_t rounded = static_cast<std::int32_t>(scaled);
    return static_cast<std::uint16_t>(std::clamp<std::int32_t>(rounded, 0, kClassicChiptuneUnityQ12));
}

std::int16_t soft_limit_and_clamp_pcm_i16(std::int32_t sample) noexcept {
    constexpr std::int32_t kKnee = 24576;
    if (sample > kKnee) {
        const std::int32_t excess = sample - kKnee;
        sample = kKnee + (excess / (1 + (excess / 8192)));
    } else if (sample < -kKnee) {
        const std::int32_t excess = -sample - kKnee;
        sample = -(kKnee + (excess / (1 + (excess / 8192))));
    }
    return clamp_chiptune_pcm_i16(sample);
}

} // namespace

std::string_view classic_chiptune_theme_id(ClassicChiptuneTheme theme) noexcept {
    const std::size_t idx = static_cast<std::size_t>(theme);
    if (idx < kThemeSpecs.size()) {
        return kThemeSpecs[idx].id;
    }
    return "unknown";
}

std::optional<ClassicChiptuneTheme> parse_classic_chiptune_theme(std::string_view id) noexcept {
    for (const auto& spec : kThemeSpecs) {
        if (spec.id == id) {
            return spec.theme;
        }
    }
    return std::nullopt;
}

const std::array<ClassicChiptuneTheme, kClassicChiptuneThemeCount>& all_classic_chiptune_themes() noexcept {
    return kAllThemes;
}

bool should_use_custom_pack_bgm(const CustomPackBgmOverrideMetadata& metadata) noexcept {
    if (!metadata.pack_loaded || !metadata.pack_enabled ||
        !metadata.theme_has_override || !metadata.allow_custom_bgm_overrides) {
        return false;
    }
    return metadata.override_format == ClassicBgmSourceFormat::custom_wav ||
           metadata.override_format == ClassicBgmSourceFormat::custom_ogg;
}

bool should_use_custom_pack_bgm(
    bool custom_pack_loaded,
    bool theme_has_override,
    ClassicBgmSourceFormat format,
    bool allow_overrides) noexcept {
    CustomPackBgmOverrideMetadata meta{};
    meta.pack_loaded = custom_pack_loaded;
    meta.pack_enabled = true;
    meta.theme_has_override = theme_has_override;
    meta.allow_custom_bgm_overrides = allow_overrides;
    meta.override_format = format;
    return should_use_custom_pack_bgm(meta);
}

BgmSourceResolution resolve_bgm_playback_source(
    ClassicChiptuneTheme /*theme*/,
    const CustomPackBgmOverrideMetadata& metadata) noexcept {
    BgmSourceResolution out{};
    if (!should_use_custom_pack_bgm(metadata)) {
        out.use_custom_pack = false;
        out.source = BgmPlaybackSource::builtin_chiptune_sequencer;
        out.effective_priority = 0;
        return out;
    }
    out.use_custom_pack = true;
    out.source = (metadata.override_format == ClassicBgmSourceFormat::custom_ogg)
        ? BgmPlaybackSource::custom_pack_ogg
        : BgmPlaybackSource::custom_pack_wav;
    out.effective_priority = metadata.pack_priority;
    return out;
}

std::uint64_t fnv1a_64_pcm(const std::int16_t* samples, std::size_t sample_count) noexcept {
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    if (samples == nullptr) {
        return hash;
    }
    for (std::size_t i = 0u; i < sample_count; ++i) {
        const std::uint16_t raw = static_cast<std::uint16_t>(samples[i]);
        hash ^= static_cast<std::uint8_t>(raw & 0xFFu);
        hash *= 0x100000001B3ULL;
        hash ^= static_cast<std::uint8_t>((raw >> 8u) & 0xFFu);
        hash *= 0x100000001B3ULL;
    }
    return hash;
}

std::int16_t clamp_chiptune_pcm_i16(std::int32_t sample) noexcept {
    if (sample > static_cast<std::int32_t>(kClassicChiptuneMaxAbsPcm)) {
        return kClassicChiptuneMaxAbsPcm;
    }
    if (sample < -static_cast<std::int32_t>(kClassicChiptuneMaxAbsPcm)) {
        return static_cast<std::int16_t>(-static_cast<std::int32_t>(kClassicChiptuneMaxAbsPcm));
    }
    return static_cast<std::int16_t>(sample);
}

ClassicBgmDirectorDecision select_classic_bgm_theme_for_context(
    const ClassicBgmDirectorContext& context) noexcept {
    ClassicBgmDirectorDecision decision{};
    decision.stage_valid = (context.stage_number >= 1u && context.stage_number <= 34u);

    ClassicChiptuneTheme stage_theme = ClassicChiptuneTheme::sao_paulo_match;
    if (context.stage_number >= 34u) {
        stage_theme = ClassicChiptuneTheme::brazil_final_match;
    } else if (context.stage_number >= 16u) {
        stage_theme = ClassicChiptuneTheme::world_youth_match;
    } else if (context.stage_number >= 7u) {
        stage_theme = ClassicChiptuneTheme::japan_youth_match;
    } else {
        stage_theme = ClassicChiptuneTheme::sao_paulo_match;
    }

    switch (context.phase) {
    case ClassicBgmMatchPhase::title_screen:
        decision.theme = ClassicChiptuneTheme::title_theme;
        decision.recommended_crossfade_ms = 200u;
        break;
    case ClassicBgmMatchPhase::password_menu:
        decision.theme = ClassicChiptuneTheme::password_menu;
        decision.recommended_crossfade_ms = 180u;
        break;
    case ClassicBgmMatchPhase::rival_duel:
        decision.theme = ClassicChiptuneTheme::rival_duel_tension;
        decision.recommended_crossfade_ms = 80u;
        break;
    case ClassicBgmMatchPhase::special_shot:
        decision.theme = ClassicChiptuneTheme::special_shot_climax;
        decision.recommended_crossfade_ms = 60u;
        break;
    case ClassicBgmMatchPhase::halftime_tactics:
        decision.theme = ClassicChiptuneTheme::halftime_tactics;
        decision.recommended_crossfade_ms = 250u;
        break;
    case ClassicBgmMatchPhase::penalty_shootout:
        decision.theme = ClassicChiptuneTheme::penalty_shootout;
        decision.recommended_crossfade_ms = 200u;
        break;
    case ClassicBgmMatchPhase::victory_result:
        decision.theme = ClassicChiptuneTheme::victory_fanfare;
        decision.recommended_crossfade_ms = 150u;
        break;
    case ClassicBgmMatchPhase::defeat_result:
        decision.theme = ClassicChiptuneTheme::defeat_reflect;
        decision.recommended_crossfade_ms = 250u;
        break;
    case ClassicBgmMatchPhase::extra_time:
    case ClassicBgmMatchPhase::kickoff_or_field_play:
    default:
        decision.theme = stage_theme;
        decision.recommended_crossfade_ms = 220u;
        break;
    }

    const bool is_live_match_phase =
        context.phase == ClassicBgmMatchPhase::kickoff_or_field_play ||
        context.phase == ClassicBgmMatchPhase::extra_time ||
        context.phase == ClassicBgmMatchPhase::rival_duel ||
        context.phase == ClassicBgmMatchPhase::special_shot ||
        context.phase == ClassicBgmMatchPhase::penalty_shootout;

    if (is_live_match_phase) {
        if (context.is_sudden_death) {
            decision.urgency_active = true;
            decision.tempo_scale_q12 = 4710u; // ~1.15x sudden-death urgency
        } else if (context.clock_seconds_remaining <= 15u) {
            decision.urgency_active = true;
            decision.tempo_scale_q12 = 4608u; // 1.125x final-seconds scramble
        } else if (context.clock_seconds_remaining <= 30u ||
                   (context.is_second_half_or_late && context.clock_seconds_remaining <= 60u)) {
            decision.urgency_active = true;
            decision.tempo_scale_q12 = 4403u; // ~1.075x late-clock push
        } else if (context.phase == ClassicBgmMatchPhase::extra_time) {
            decision.urgency_active = true;
            decision.tempo_scale_q12 = 4352u; // ~1.0625x extra-time intensity
        }
    }

    return decision;
}

std::string export_chiptune_manifest_json(std::uint32_t sample_rate) {
    const std::uint32_t effective_rate = (sample_rate == 44100u || sample_rate == 48000u)
        ? sample_rate
        : kClassicChiptuneSampleRate;
    std::ostringstream os;
    os << "{\n";
    os << "  \"schema_version\": 1,\n";
    os << "  \"engine\": \"captain_classic_chiptune_4ch\",\n";
    os << "  \"sample_rate\": " << effective_rate << ",\n";
    os << "  \"channels\": [\"pulse1\", \"pulse2\", \"triangle\", \"noise\"],\n";
    os << "  \"theme_count\": " << kClassicChiptuneThemeCount << ",\n";
    os << "  \"themes\": [\n";
    for (std::size_t i = 0u; i < kThemeSpecs.size(); ++i) {
        const auto& spec = kThemeSpecs[i];
        const std::uint32_t sps = scaled_samples_per_step(spec.samples_per_step_44100, effective_rate);
        const std::uint16_t loop_start = std::min<std::uint16_t>(
            spec.loop_start_step,
            spec.step_count > 0u ? static_cast<std::uint16_t>(spec.step_count - 1u) : 0u);
        const std::uint64_t intro_samples = static_cast<std::uint64_t>(loop_start) * static_cast<std::uint64_t>(sps);
        const std::uint64_t loop_samples = static_cast<std::uint64_t>(spec.step_count - loop_start) * static_cast<std::uint64_t>(sps);
        const std::uint64_t total_samples = static_cast<std::uint64_t>(spec.step_count) * static_cast<std::uint64_t>(sps);
        os << "    {"
           << "\"index\": " << i << ", "
           << "\"id\": \"" << spec.id << "\", "
           << "\"samples_per_step\": " << sps << ", "
           << "\"step_count\": " << spec.step_count << ", "
           << "\"loop_start_step\": " << loop_start << ", "
           << "\"intro_samples\": " << intro_samples << ", "
           << "\"loop_samples\": " << loop_samples << ", "
           << "\"total_samples\": " << total_samples
           << "}";
        if (i + 1u < kThemeSpecs.size()) {
            os << ",";
        }
        os << "\n";
    }
    os << "  ],\n";
    os << "  \"stage_director_arcs\": [\n";
    os << "    {\"arc\": \"sao_paulo\", \"stage_min\": 1, \"stage_max\": 6, \"default_theme\": \"sao_paulo_match\"},\n";
    os << "    {\"arc\": \"japan_youth\", \"stage_min\": 7, \"stage_max\": 15, \"default_theme\": \"japan_youth_match\"},\n";
    os << "    {\"arc\": \"world_youth\", \"stage_min\": 16, \"stage_max\": 33, \"default_theme\": \"world_youth_match\"},\n";
    os << "    {\"arc\": \"brazil_final\", \"stage_min\": 34, \"stage_max\": 34, \"default_theme\": \"brazil_final_match\"}\n";
    os << "  ]\n";
    os << "}\n";
    return os.str();
}

ClassicChiptuneSequencer::ClassicChiptuneSequencer(std::uint32_t sample_rate) noexcept {
    if (!set_sample_rate(sample_rate)) {
        sample_rate_ = kClassicChiptuneSampleRate;
    }
}

bool ClassicChiptuneSequencer::set_sample_rate(std::uint32_t sample_rate) noexcept {
    if (sample_rate != 44100u && sample_rate != 48000u) {
        return false;
    }
    if (sample_rate_ != sample_rate) {
        sample_rate_ = sample_rate;
        if (active_deck_.active) {
            const auto& spec = spec_for(active_deck_.theme);
            active_deck_.samples_per_step =
                effective_samples_per_step(spec.samples_per_step_44100, sample_rate_, tempo_scale_q12_);
        }
        if (fading_deck_.active) {
            const auto& spec = spec_for(fading_deck_.theme);
            fading_deck_.samples_per_step =
                effective_samples_per_step(spec.samples_per_step_44100, sample_rate_, tempo_scale_q12_);
        }
    }
    return true;
}

void ClassicChiptuneSequencer::play_theme(ClassicChiptuneTheme theme) noexcept {
    fading_deck_ = detail::SequencerDeck{};
    crossfade_pos_samples_ = 0u;
    crossfade_total_samples_ = 0u;
    init_deck_for_theme(active_deck_, theme, sample_rate_, tempo_scale_q12_);
}

void ClassicChiptuneSequencer::crossfade_to(ClassicChiptuneTheme theme, std::uint32_t crossfade_ms) noexcept {
    if (crossfade_ms == 0u || !active_deck_.active) {
        play_theme(theme);
        return;
    }
    if (active_deck_.theme == theme && !is_crossfading()) {
        return;
    }
    fading_deck_ = active_deck_;
    init_deck_for_theme(active_deck_, theme, sample_rate_, tempo_scale_q12_);
    const std::uint32_t clamped_ms = std::min<std::uint32_t>(crossfade_ms, 10000u);
    const std::uint64_t fade_samples =
        (static_cast<std::uint64_t>(clamped_ms) * static_cast<std::uint64_t>(sample_rate_)) / 1000ULL;
    crossfade_total_samples_ = static_cast<std::uint32_t>(std::max<std::uint64_t>(1ULL, fade_samples));
    crossfade_pos_samples_ = 0u;
}

void ClassicChiptuneSequencer::stop(std::uint32_t fade_out_ms) noexcept {
    if (fade_out_ms == 0u || !active_deck_.active) {
        active_deck_ = detail::SequencerDeck{};
        fading_deck_ = detail::SequencerDeck{};
        crossfade_pos_samples_ = 0u;
        crossfade_total_samples_ = 0u;
        return;
    }
    fading_deck_ = active_deck_;
    active_deck_ = detail::SequencerDeck{};
    const std::uint32_t clamped_ms = std::min<std::uint32_t>(fade_out_ms, 10000u);
    const std::uint64_t fade_samples =
        (static_cast<std::uint64_t>(clamped_ms) * static_cast<std::uint64_t>(sample_rate_)) / 1000ULL;
    crossfade_total_samples_ = static_cast<std::uint32_t>(std::max<std::uint64_t>(1ULL, fade_samples));
    crossfade_pos_samples_ = 0u;
}

void ClassicChiptuneSequencer::reset() noexcept {
    active_deck_ = detail::SequencerDeck{};
    fading_deck_ = detail::SequencerDeck{};
    crossfade_pos_samples_ = 0u;
    crossfade_total_samples_ = 0u;
    master_gain_q12_ = kClassicChiptuneUnityQ12;
    tempo_scale_q12_ = kClassicChiptuneUnityQ12;
    duck_q12_ = kClassicChiptuneUnityQ12;
    duck_env_q12_ = kClassicChiptuneUnityQ12;
    duck_env_target_q12_ = kClassicChiptuneUnityQ12;
    duck_hold_remaining_ = 0u;
    duck_release_pos_ = 0u;
    duck_release_total_ = 0u;
    channel_mute_mask_ = 0u;
    channel_solo_mask_ = 0u;
}

void ClassicChiptuneSequencer::set_duck_factor_q12(std::uint16_t duck_q12) noexcept {
    duck_q12_ = std::min<std::uint16_t>(duck_q12, kClassicChiptuneUnityQ12);
}

void ClassicChiptuneSequencer::set_duck_factor(float duck_factor) noexcept {
    duck_q12_ = float_to_q12(duck_factor);
}

void ClassicChiptuneSequencer::trigger_duck_envelope(
    std::uint16_t target_q12,
    std::uint32_t hold_ms,
    std::uint32_t release_ms) noexcept {
    const std::uint16_t clamped_target = std::min<std::uint16_t>(target_q12, kClassicChiptuneUnityQ12);
    duck_env_target_q12_ = std::min<std::uint16_t>(duck_env_q12_, clamped_target);
    duck_env_q12_ = duck_env_target_q12_;
    const std::uint32_t clamped_hold_ms = std::min<std::uint32_t>(hold_ms, 10000u);
    const std::uint32_t clamped_release_ms = std::clamp<std::uint32_t>(release_ms, 1u, 10000u);
    duck_hold_remaining_ = static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(clamped_hold_ms) * static_cast<std::uint64_t>(sample_rate_)) / 1000ULL);
    const std::uint64_t release_samples =
        (static_cast<std::uint64_t>(clamped_release_ms) * static_cast<std::uint64_t>(sample_rate_)) / 1000ULL;
    duck_release_total_ = static_cast<std::uint32_t>(std::max<std::uint64_t>(1ULL, release_samples));
    duck_release_pos_ = 0u;
}

std::uint16_t ClassicChiptuneSequencer::effective_duck_factor_q12() const noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(duck_q12_) * static_cast<std::uint32_t>(duck_env_q12_)) >> 12u);
}

void ClassicChiptuneSequencer::set_master_gain_q12(std::uint16_t gain_q12) noexcept {
    master_gain_q12_ = std::min<std::uint16_t>(gain_q12, kClassicChiptuneUnityQ12);
}

void ClassicChiptuneSequencer::set_master_gain(float gain) noexcept {
    master_gain_q12_ = float_to_q12(gain);
}

void ClassicChiptuneSequencer::set_tempo_scale_q12(std::uint16_t tempo_q12) noexcept {
    const std::uint16_t clamped = std::clamp<std::uint16_t>(tempo_q12, 2048u, 8192u);
    if (tempo_scale_q12_ == clamped) {
        return;
    }
    tempo_scale_q12_ = clamped;
    if (active_deck_.active) {
        const auto& spec = spec_for(active_deck_.theme);
        active_deck_.samples_per_step =
            effective_samples_per_step(spec.samples_per_step_44100, sample_rate_, tempo_scale_q12_);
    }
    if (fading_deck_.active) {
        const auto& spec = spec_for(fading_deck_.theme);
        fading_deck_.samples_per_step =
            effective_samples_per_step(spec.samples_per_step_44100, sample_rate_, tempo_scale_q12_);
    }
}

ClassicBgmDirectorDecision ClassicChiptuneSequencer::apply_director_context(
    const ClassicBgmDirectorContext& context) noexcept {
    const ClassicBgmDirectorDecision decision = select_classic_bgm_theme_for_context(context);
    set_tempo_scale_q12(decision.tempo_scale_q12);
    if (!active_deck_.active) {
        play_theme(decision.theme);
    } else if (active_deck_.theme != decision.theme) {
        crossfade_to(decision.theme, decision.recommended_crossfade_ms);
    }
    return decision;
}

void ClassicChiptuneSequencer::set_channel_mute_mask(std::uint8_t mute_mask) noexcept {
    channel_mute_mask_ = mute_mask & kChiptuneChannelMaskAll;
}

void ClassicChiptuneSequencer::set_channel_muted(ChiptuneChannelMask channel, bool muted) noexcept {
    const std::uint8_t bit = chiptune_channel_bit(channel);
    if (muted) {
        channel_mute_mask_ = static_cast<std::uint8_t>(channel_mute_mask_ | bit);
    } else {
        channel_mute_mask_ = static_cast<std::uint8_t>(channel_mute_mask_ & static_cast<std::uint8_t>(~bit));
    }
    channel_mute_mask_ &= kChiptuneChannelMaskAll;
}

void ClassicChiptuneSequencer::set_channel_solo_mask(std::uint8_t solo_mask) noexcept {
    channel_solo_mask_ = solo_mask & kChiptuneChannelMaskAll;
}

void ClassicChiptuneSequencer::set_channel_solo(ChiptuneChannelMask channel, bool solo) noexcept {
    const std::uint8_t bit = chiptune_channel_bit(channel);
    if (solo) {
        channel_solo_mask_ = static_cast<std::uint8_t>(channel_solo_mask_ | bit);
    } else {
        channel_solo_mask_ = static_cast<std::uint8_t>(channel_solo_mask_ & static_cast<std::uint8_t>(~bit));
    }
    channel_solo_mask_ &= kChiptuneChannelMaskAll;
}

std::uint8_t ClassicChiptuneSequencer::effective_channel_mask() const noexcept {
    const std::uint8_t solo_gate = (channel_solo_mask_ == 0u)
        ? kChiptuneChannelMaskAll
        : static_cast<std::uint8_t>(channel_solo_mask_ & kChiptuneChannelMaskAll);
    return static_cast<std::uint8_t>(
        solo_gate & static_cast<std::uint8_t>(~channel_mute_mask_ & kChiptuneChannelMaskAll));
}

ChiptuneVoiceTelemetrySnapshot ClassicChiptuneSequencer::voice_telemetry() const noexcept {
    ChiptuneVoiceTelemetrySnapshot snap{};
    const bool yield_to_external = yield_to_custom_pack_ && should_use_custom_pack_bgm(custom_pack_meta_);
    const std::uint8_t eff_mask = effective_channel_mask();

    snap.playing = is_playing();
    snap.crossfading = is_crossfading();
    snap.overridden_by_custom_pack = is_overridden_by_custom_pack();
    snap.active_theme = active_deck_.theme;
    snap.fading_theme = fading_deck_.theme;
    snap.step_index = active_deck_.step_index;
    snap.step_count = active_deck_.step_count;
    snap.loop_count = active_deck_.loop_count;
    snap.samples_rendered = active_deck_.samples_rendered;
    snap.tempo_scale_q12 = tempo_scale_q12_;
    snap.effective_duck_q12 = effective_duck_factor_q12();
    snap.master_gain_q12 = master_gain_q12_;
    snap.mute_mask = channel_mute_mask_;
    snap.solo_mask = channel_solo_mask_;
    snap.effective_channel_mask = eff_mask;

    const auto fill_pulse = [&](const detail::PulseChannelState& osc, ChiptuneChannelMask bit_flag) {
        ChiptuneChannelTelemetry ch{};
        ch.active = active_deck_.active && osc.active && osc.vol_q8 >= 128u;
        ch.audible = ch.active && !yield_to_external && ((eff_mask & chiptune_channel_bit(bit_flag)) != 0u);
        ch.freq_hz_q4 = osc.freq_q4;
        ch.volume_0_15 = static_cast<std::uint8_t>(std::min<std::uint32_t>(15u, (osc.vol_q8 + 128u) >> 8u));
        ch.duty_or_mode = static_cast<std::uint8_t>(osc.duty);
        return ch;
    };

    snap.pulse1 = fill_pulse(active_deck_.p1, ChiptuneChannelMask::pulse1);
    snap.pulse2 = fill_pulse(active_deck_.p2, ChiptuneChannelMask::pulse2);

    snap.triangle.active = active_deck_.active && active_deck_.tri.gated && active_deck_.tri.declick_q8 > 0u;
    snap.triangle.audible = snap.triangle.active && !yield_to_external &&
                            ((eff_mask & chiptune_channel_bit(ChiptuneChannelMask::triangle)) != 0u);
    snap.triangle.freq_hz_q4 = active_deck_.tri.freq_q4;
    snap.triangle.volume_0_15 = static_cast<std::uint8_t>((active_deck_.tri.declick_q8 * 15u) >> 8u);
    snap.triangle.duty_or_mode = 0u;

    snap.noise.active = active_deck_.active && active_deck_.noise.active && active_deck_.noise.vol_q8 >= 128u;
    snap.noise.audible = snap.noise.active && !yield_to_external &&
                         ((eff_mask & chiptune_channel_bit(ChiptuneChannelMask::noise)) != 0u);
    snap.noise.freq_hz_q4 = 0u;
    snap.noise.volume_0_15 = static_cast<std::uint8_t>(
        std::min<std::uint32_t>(15u, (active_deck_.noise.vol_q8 + 128u) >> 8u));
    snap.noise.duty_or_mode = active_deck_.noise.short_mode ? 1u : 0u;

    return snap;
}

void ClassicChiptuneSequencer::set_custom_pack_override_metadata(
    const CustomPackBgmOverrideMetadata& metadata) noexcept {
    custom_pack_meta_ = metadata;
}

bool ClassicChiptuneSequencer::is_overridden_by_custom_pack() const noexcept {
    return should_use_custom_pack_bgm(custom_pack_meta_);
}

ChiptuneThemeInfo ClassicChiptuneSequencer::theme_info(ClassicChiptuneTheme theme) const noexcept {
    const ChiptuneThemeSpec& spec = spec_for(theme);
    const std::uint32_t sps = scaled_samples_per_step(spec.samples_per_step_44100, sample_rate_);
    const std::uint16_t loop_start = std::min<std::uint16_t>(
        spec.loop_start_step,
        spec.step_count > 0u ? static_cast<std::uint16_t>(spec.step_count - 1u) : 0u);
    const std::uint64_t intro_steps = static_cast<std::uint64_t>(loop_start);
    const std::uint64_t loop_steps = static_cast<std::uint64_t>(spec.step_count - loop_start);
    ChiptuneThemeInfo info{};
    info.theme = spec.theme;
    info.id = spec.id;
    info.sample_rate = sample_rate_;
    info.samples_per_step = sps;
    info.step_count = spec.step_count;
    info.loop_start_step = loop_start;
    info.intro_samples = intro_steps * static_cast<std::uint64_t>(sps);
    info.loop_samples = loop_steps * static_cast<std::uint64_t>(sps);
    info.total_samples = static_cast<std::uint64_t>(spec.step_count) * static_cast<std::uint64_t>(sps);
    return info;
}

std::int32_t ClassicChiptuneSequencer::step_deck_sample(detail::SequencerDeck& deck) noexcept {
    if (!deck.active || deck.step_count == 0u || deck.samples_per_step == 0u) {
        return 0;
    }
    const ChiptuneThemeSpec& spec = spec_for(deck.theme);

    if (deck.sample_in_step >= deck.samples_per_step) {
        deck.sample_in_step = 0u;
        ++deck.step_index;
        if (deck.step_index >= deck.step_count) {
            deck.step_index = deck.loop_start_step;
            ++deck.loop_count;
        }
        trigger_deck_step(deck, spec, sample_rate_);
    }

    deck.tick_accum += 240u;
    while (deck.tick_accum >= sample_rate_) {
        deck.tick_accum -= sample_rate_;
        tick_pulse_240hz(deck.p1, sample_rate_);
        tick_pulse_240hz(deck.p2, sample_rate_);
        tick_noise_240hz(deck.noise);
    }

    const std::int32_t p1_out = step_pulse_sample(deck.p1);
    const std::int32_t p2_out = step_pulse_sample(deck.p2);
    const std::int32_t tri_out = step_triangle_sample(deck.tri);
    const std::int32_t noise_out = step_noise_sample(deck.noise, sample_rate_);

    ++deck.sample_in_step;
    ++deck.samples_rendered;

    const std::uint8_t eff_mask = effective_channel_mask();
    std::int32_t sum = 0;
    if ((eff_mask & chiptune_channel_bit(ChiptuneChannelMask::pulse1)) != 0u) {
        sum += p1_out;
    }
    if ((eff_mask & chiptune_channel_bit(ChiptuneChannelMask::pulse2)) != 0u) {
        sum += p2_out;
    }
    if ((eff_mask & chiptune_channel_bit(ChiptuneChannelMask::triangle)) != 0u) {
        sum += tri_out;
    }
    if ((eff_mask & chiptune_channel_bit(ChiptuneChannelMask::noise)) != 0u) {
        sum += noise_out;
    }
    return sum;
}

std::uint16_t ClassicChiptuneSequencer::step_duck_envelope_sample() noexcept {
    if (duck_hold_remaining_ > 0u) {
        --duck_hold_remaining_;
        return duck_env_q12_;
    }
    if (duck_release_total_ > 0u && duck_release_pos_ < duck_release_total_) {
        ++duck_release_pos_;
        const std::uint32_t delta = static_cast<std::uint32_t>(kClassicChiptuneUnityQ12 - duck_env_target_q12_);
        const std::uint32_t offset = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(delta) * static_cast<std::uint64_t>(duck_release_pos_)) /
            static_cast<std::uint64_t>(duck_release_total_));
        duck_env_q12_ = static_cast<std::uint16_t>(
            std::min<std::uint32_t>(kClassicChiptuneUnityQ12, static_cast<std::uint32_t>(duck_env_target_q12_) + offset));
        if (duck_release_pos_ >= duck_release_total_) {
            duck_env_q12_ = kClassicChiptuneUnityQ12;
            duck_env_target_q12_ = kClassicChiptuneUnityQ12;
            duck_release_total_ = 0u;
            duck_release_pos_ = 0u;
        }
    }
    return duck_env_q12_;
}

void ClassicChiptuneSequencer::render_pcm_frames(
    std::int16_t* mono_pcm_out,
    std::size_t frame_count) noexcept {
    if (mono_pcm_out == nullptr || frame_count == 0u) {
        return;
    }

    const bool yield_to_external = yield_to_custom_pack_ && should_use_custom_pack_bgm(custom_pack_meta_);

    for (std::size_t i = 0u; i < frame_count; ++i) {
        const std::uint16_t env_duck_q12 = step_duck_envelope_sample();
        const std::int32_t eff_duck_q12 = static_cast<std::int32_t>(
            (static_cast<std::uint32_t>(duck_q12_) * static_cast<std::uint32_t>(env_duck_q12)) >> 12u);

        const std::int32_t active_sample = active_deck_.active ? step_deck_sample(active_deck_) : 0;
        std::int32_t mixed_sample = active_sample;

        if (crossfade_total_samples_ > 0u && crossfade_pos_samples_ < crossfade_total_samples_) {
            const std::int32_t fade_sample = fading_deck_.active ? step_deck_sample(fading_deck_) : 0;
            const std::uint32_t pos = crossfade_pos_samples_;
            const std::uint32_t total = crossfade_total_samples_;
            const std::uint16_t gain_in = active_deck_.active ? equal_power_gain_q12(pos, total) : 0u;
            const std::uint16_t gain_out = fading_deck_.active ? equal_power_gain_q12(total - pos, total) : 0u;

            mixed_sample = static_cast<std::int32_t>(
                (static_cast<std::int64_t>(active_sample) * static_cast<std::int64_t>(gain_in) +
                 static_cast<std::int64_t>(fade_sample) * static_cast<std::int64_t>(gain_out)) >> 12);

            ++crossfade_pos_samples_;
            if (crossfade_pos_samples_ >= crossfade_total_samples_) {
                fading_deck_ = detail::SequencerDeck{};
                crossfade_pos_samples_ = 0u;
                crossfade_total_samples_ = 0u;
            }
        }

        if (yield_to_external) {
            mono_pcm_out[i] = 0;
            continue;
        }

        const std::int64_t scaled =
            (static_cast<std::int64_t>(mixed_sample) *
             static_cast<std::int64_t>(eff_duck_q12) *
             static_cast<std::int64_t>(master_gain_q12_)) >> 24;

        mono_pcm_out[i] = soft_limit_and_clamp_pcm_i16(static_cast<std::int32_t>(scaled));
    }
}

} // namespace captain
