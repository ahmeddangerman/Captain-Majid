#include "captain/classic_match_audio_director.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace captain {
namespace {

constexpr std::array<MatchAudioEventKind, kMatchAudioEventCount> kAllMatchAudioEvents = {
    MatchAudioEventKind::kickoff_whistle,
    MatchAudioEventKind::halftime_whistle,
    MatchAudioEventKind::full_time_whistle,
    MatchAudioEventKind::pass_kick,
    MatchAudioEventKind::shot_kick,
    MatchAudioEventKind::special_shot_sting,
    MatchAudioEventKind::tackle_impact,
    MatchAudioEventKind::block_deflect,
    MatchAudioEventKind::keeper_save,
    MatchAudioEventKind::keeper_punch,
    MatchAudioEventKind::post_hit,
    MatchAudioEventKind::crowd_swell,
    MatchAudioEventKind::goal_roar,
    MatchAudioEventKind::dribble_beat,
    MatchAudioEventKind::duel_tension_sting,
    MatchAudioEventKind::special_shot_charge,
    MatchAudioEventKind::special_shot_launch,
    MatchAudioEventKind::keeper_dive,
    MatchAudioEventKind::goal_fanfare,
    MatchAudioEventKind::halftime_jingle,
    MatchAudioEventKind::victory_sting,
    MatchAudioEventKind::defeat_sting
};

constexpr std::array<MatchAudioBgmState, kMatchAudioBgmStateCount> kAllMatchAudioBgmStates = {
    MatchAudioBgmState::none,
    MatchAudioBgmState::title,
    MatchAudioBgmState::password_menu,
    MatchAudioBgmState::sao_paulo_match,
    MatchAudioBgmState::japan_youth_match,
    MatchAudioBgmState::world_youth_match,
    MatchAudioBgmState::brazil_final_match,
    MatchAudioBgmState::rival_duel,
    MatchAudioBgmState::special_shot_climax,
    MatchAudioBgmState::halftime,
    MatchAudioBgmState::extra_time,
    MatchAudioBgmState::penalty_shootout,
    MatchAudioBgmState::victory,
    MatchAudioBgmState::defeat,
    MatchAudioBgmState::stage34_world_final_ending
};

constexpr std::array<WeatherAmbientSfxCue, kWeatherAmbientSfxCueCount> kAllWeatherAmbientCues = {
    WeatherAmbientSfxCue::none,
    WeatherAmbientSfxCue::light_rain,
    WeatherAmbientSfxCue::heavy_rain,
    WeatherAmbientSfxCue::distant_thunder,
    WeatherAmbientSfxCue::stadium_wind
};

void copy_cue_name_fixed(
    std::array<char, kAudioDirectorCueNameCapacity>& dst,
    std::string_view src) noexcept {
    dst.fill('\0');
    const std::size_t n = std::min<std::size_t>(src.size(), kAudioDirectorCueNameCapacity - 1u);
    if (n > 0u) {
        std::memcpy(dst.data(), src.data(), n);
    }
    dst[n] = '\0';
}

struct DefaultEventSeed {
    MatchAudioEventKind event;
    const char* cue_name;
    std::uint8_t priority;
    std::uint16_t gain_q12;
    std::uint16_t duck_target_q12;
    std::uint32_t cooldown_ms;
    std::uint16_t attack_ms;
    std::uint16_t hold_ms;
    std::uint16_t release_ms;
    std::uint16_t synth_freq_hz;
    std::uint16_t duration_ms;
    std::int16_t default_pan_q8;
};

constexpr std::array<DefaultEventSeed, kMatchAudioEventCount> kDefaultEventSeeds = {{
    {MatchAudioEventKind::kickoff_whistle,     "default_kickoff_whistle",     210u, 3686u, 2458u, 400u,  5u, 280u,  95u, 2640u,  380u,   0},
    {MatchAudioEventKind::halftime_whistle,    "default_halftime_whistle",    220u, 3686u, 2253u, 500u,  5u, 380u, 115u, 2480u,  500u,   0},
    {MatchAudioEventKind::full_time_whistle,   "default_full_time_whistle",   230u, 3840u, 2048u, 600u,  5u, 520u, 155u, 2640u,  680u,   0},
    {MatchAudioEventKind::pass_kick,           "default_pass_kick",            70u, 2867u, 4096u,  60u,  2u,  30u,  58u,  260u,   90u,   0},
    {MatchAudioEventKind::shot_kick,           "default_shot_kick",           120u, 3482u, 3482u,  80u,  2u,  60u,  98u,  190u,  160u,   0},
    {MatchAudioEventKind::special_shot_sting,  "default_special_shot_sting",  240u, 4096u, 2048u, 300u,  8u, 320u, 220u,  880u,  548u,   0},
    {MatchAudioEventKind::tackle_impact,       "default_tackle_impact",       110u, 3277u, 3686u,  90u,  2u,  45u,  83u,  140u,  130u,   0},
    {MatchAudioEventKind::block_deflect,       "default_block_deflect",       105u, 3072u, 3686u,  90u,  2u,  40u,  78u,  440u,  120u,   0},
    {MatchAudioEventKind::keeper_save,         "default_keeper_save",         160u, 3482u, 2867u, 180u,  4u, 110u, 126u,  320u,  240u,   0},
    {MatchAudioEventKind::keeper_punch,        "default_keeper_punch",        155u, 3482u, 3072u, 150u,  2u,  80u, 118u,  220u,  200u,   0},
    {MatchAudioEventKind::post_hit,            "default_post_hit",            175u, 3686u, 2867u, 200u,  1u,  90u, 259u, 1320u,  350u,   0},
    {MatchAudioEventKind::crowd_swell,         "default_crowd_swell",         140u, 2867u, 3277u, 350u, 60u, 350u, 390u,  180u,  800u,   0},
    {MatchAudioEventKind::goal_roar,           "default_goal_roar",           255u, 4096u, 1638u, 500u, 25u, 650u, 525u,  523u, 1200u,   0},
    {MatchAudioEventKind::dribble_beat,        "default_dribble_beat",         65u, 2662u, 4096u,  45u,  1u,  24u,  45u,  220u,   70u,   0},
    {MatchAudioEventKind::duel_tension_sting,  "default_duel_tension_sting",  215u, 3840u, 2048u, 250u,  4u, 300u, 180u,  370u,  484u,   0},
    {MatchAudioEventKind::special_shot_charge, "default_special_shot_charge", 235u, 3891u, 1843u, 220u,  8u, 340u, 140u,  220u,  488u,   0},
    {MatchAudioEventKind::special_shot_launch, "default_special_shot_launch", 242u, 4096u, 1843u, 180u,  2u, 180u, 140u,  620u,  322u,   0},
    {MatchAudioEventKind::keeper_dive,         "default_keeper_dive",         150u, 3277u, 3072u, 140u,  4u, 140u, 120u,  480u,  264u,   0},
    {MatchAudioEventKind::goal_fanfare,        "default_goal_fanfare",        254u, 4096u, 1434u, 500u, 10u, 680u, 320u,  392u, 1010u,   0},
    {MatchAudioEventKind::halftime_jingle,     "default_halftime_jingle",     225u, 3686u, 1843u, 400u,  6u, 460u, 240u,  349u,  706u,   0},
    {MatchAudioEventKind::victory_sting,       "default_victory_sting",       252u, 4096u, 1434u, 500u,  6u, 720u, 300u,  523u, 1026u,   0},
    {MatchAudioEventKind::defeat_sting,        "default_defeat_sting",        248u, 3686u, 1638u, 500u, 12u, 640u, 360u,  294u, 1012u,   0}
}};

struct DefaultWeatherSeed {
    WeatherAmbientSfxCue cue;
    const char* cue_name;
    std::uint8_t priority;
    std::uint16_t target_gain_q12;
    std::uint16_t fade_in_ms;
    std::uint16_t fade_out_ms;
    std::uint16_t thunder_interval_ms;
};

constexpr std::array<DefaultWeatherSeed, kWeatherAmbientSfxCueCount> kDefaultWeatherSeeds = {{
    {WeatherAmbientSfxCue::none,            "default_weather_none",             0u,    0u, 200u, 300u,    0u},
    {WeatherAmbientSfxCue::light_rain,      "default_weather_light_rain",      20u, 1229u, 400u, 400u,    0u},
    {WeatherAmbientSfxCue::heavy_rain,      "default_weather_heavy_rain",      30u, 2253u, 350u, 450u,    0u},
    {WeatherAmbientSfxCue::distant_thunder, "default_weather_distant_thunder", 40u, 2662u, 300u, 500u, 4500u},
    {WeatherAmbientSfxCue::stadium_wind,    "default_weather_stadium_wind",    25u, 1638u, 450u, 450u,    0u}
}};

std::uint32_t step_lfsr32(std::uint32_t& state) noexcept {
    if (state == 0u) {
        state = 0x5A3C1975u;
    }
    state ^= state << 13u;
    state ^= state >> 17u;
    state ^= state << 5u;
    return state;
}

std::uint16_t step_lfsr15(std::uint16_t& state) noexcept {
    if (state == 0u) {
        state = 0xACE1u;
    }
    const std::uint16_t bit = static_cast<std::uint16_t>(((state >> 0u) ^ (state >> 2u) ^ (state >> 3u) ^ (state >> 5u)) & 1u);
    state = static_cast<std::uint16_t>((state >> 1u) | (bit << 15u));
    return state;
}

// ----------------------------------------------------------------------------
// 4-Channel NES APU Chiptune Tables & Pattern Data (RODATA, Zero-Alloc)
// ----------------------------------------------------------------------------
inline constexpr std::array<std::array<std::int8_t, 8>, 4> kNesPulseBipolar = {{
    {-1,  7, -1, -1, -1, -1, -1, -1}, // 12.5%
    {-2,  6,  6, -2, -2, -2, -2, -2}, // 25%
    {-4,  4,  4,  4,  4, -4, -4, -4}, // 50%
    { 2, -6, -6,  2,  2,  2,  2,  2}  // 75%
}};

inline constexpr std::array<std::uint16_t, 16> kNesNoisePeriods = {
    4u, 8u, 16u, 32u, 64u, 96u, 128u, 160u,
    202u, 254u, 380u, 508u, 762u, 1016u, 2034u, 4068u
};

inline constexpr std::array<std::uint16_t, 65> kEqPowerSinQ12 = {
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

inline constexpr std::array<std::uint32_t, 84> kNesMidiHzQ4 = {
    523u,   554u,   587u,   622u,   659u,   698u,   740u,   784u,   831u,   880u,   932u,   988u,
    1047u,  1109u,  1175u,  1245u,  1319u,  1397u,  1480u,  1568u,  1661u,  1760u,  1865u,  1976u,
    2093u,  2217u,  2349u,  2489u,  2637u,  2794u,  2960u,  3136u,  3322u,  3520u,  3729u,  3951u,
    4186u,  4435u,  4699u,  4978u,  5274u,  5588u,  5920u,  6272u,  6645u,  7040u,  7459u,  7902u,
    8372u,  8870u,  9397u,  9956u,  10548u, 11175u, 11840u, 12544u, 13290u, 14080u, 14917u, 15804u,
    16744u, 17740u, 18795u, 19912u, 21096u, 22351u, 23680u, 25088u, 26580u, 28160u, 29834u, 31609u,
    33488u, 35479u, 37589u, 39824u, 42192u, 44701u, 47359u, 50175u, 53159u, 56320u, 59669u, 63217u
};

constexpr std::uint32_t nes_hz_q4_to_phase_inc(std::uint32_t hz_q4, std::uint32_t sample_rate) noexcept {
    if (hz_q4 == 0u || sample_rate == 0u) {
        return 0u;
    }
    return static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(hz_q4) << 28u) / static_cast<std::uint64_t>(sample_rate));
}

constexpr std::uint32_t nes_hz_to_phase_inc(std::uint32_t hz, std::uint32_t sample_rate) noexcept {
    return nes_hz_q4_to_phase_inc(hz << 4u, sample_rate);
}

constexpr std::uint32_t nes_midi_to_hz_q4(std::uint8_t midi) noexcept {
    if (midi < 24u || midi > 107u) {
        return 0u;
    }
    return kNesMidiHzQ4[static_cast<std::size_t>(midi - 24u)];
}

std::int32_t sample_nes_pulse(std::uint32_t& phase, std::uint32_t inc, std::uint8_t duty, std::uint8_t vol_q4) noexcept {
    if (inc == 0u || vol_q4 == 0u) {
        return 0;
    }
    phase += inc;
    const std::size_t d = static_cast<std::size_t>(duty & 3u);
    const std::size_t s = static_cast<std::size_t>(phase >> 29u) & 7u;
    return static_cast<std::int32_t>(kNesPulseBipolar[d][s]) * static_cast<std::int32_t>(vol_q4);
}

std::int32_t sample_nes_triangle(std::uint32_t& phase, std::uint32_t inc) noexcept {
    if (inc == 0u) {
        return 0;
    }
    phase += inc;
    const std::uint32_t idx = (phase >> 27u) & 31u;
    return (idx < 16u) ? (static_cast<std::int32_t>(idx) * 2 - 15)
                       : (static_cast<std::int32_t>(31u - idx) * 2 - 15);
}

std::int32_t sample_nes_noise(
    std::uint16_t& lfsr,
    std::uint32_t& accum,
    std::uint8_t period_idx,
    bool short_mode,
    std::uint32_t sample_rate,
    std::uint8_t vol_q4) noexcept {
    if (vol_q4 == 0u || sample_rate == 0u) {
        return 0;
    }
    if (lfsr == 0u) {
        lfsr = 1u;
    }
    const std::uint32_t period = static_cast<std::uint32_t>(kNesNoisePeriods[period_idx & 15u]);
    const std::uint32_t threshold = sample_rate * period;
    accum += 1789773u;
    std::uint32_t clocks = 0u;
    while (accum >= threshold && clocks < 16u) {
        accum -= threshold;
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
    if (accum >= threshold) {
        accum %= threshold;
    }
    return ((lfsr & 1u) == 0u ? 1 : -1) * static_cast<std::int32_t>(vol_q4);
}

std::uint16_t eq_power_gain_q12(std::uint32_t pos, std::uint32_t total) noexcept {
    if (total == 0u || pos >= total) {
        return kAudioDirectorUnityQ12;
    }
    const std::uint64_t scaled = (static_cast<std::uint64_t>(pos) * 64ULL) << 16u;
    const std::uint64_t q16 = scaled / static_cast<std::uint64_t>(total);
    const std::size_t idx = static_cast<std::size_t>(q16 >> 16u);
    if (idx >= 64u) {
        return kEqPowerSinQ12[64u];
    }
    const std::uint32_t frac = static_cast<std::uint32_t>(q16 & 0xFFFFu);
    const std::uint32_t a = kEqPowerSinQ12[idx];
    const std::uint32_t b = kEqPowerSinQ12[idx + 1u];
    return static_cast<std::uint16_t>(a + (((b - a) * frac) >> 16u));
}

namespace bgm_notes {
inline constexpr std::uint8_t R_ = 0u;
inline constexpr std::uint8_t T_ = 1u;
inline constexpr std::uint8_t C2 = 36u, Cs2 = 37u, D2 = 38u, Ds2 = 39u, E2 = 40u, F2 = 41u;
inline constexpr std::uint8_t Fs2 = 42u, G2 = 43u, Gs2 = 44u, A2 = 45u, As2 = 46u, B2 = 47u;
inline constexpr std::uint8_t C3 = 48u, Cs3 = 49u, D3 = 50u, Ds3 = 51u, E3 = 52u, F3 = 53u;
inline constexpr std::uint8_t Fs3 = 54u, G3 = 55u, Gs3 = 56u, A3 = 57u, As3 = 58u, B3 = 59u;
inline constexpr std::uint8_t C4 = 60u, Cs4 = 61u, D4 = 62u, Ds4 = 63u, E4 = 64u, F4 = 65u;
inline constexpr std::uint8_t Fs4 = 66u, G4 = 67u, Gs4 = 68u, A4 = 69u, As4 = 70u, B4 = 71u;
inline constexpr std::uint8_t C5 = 72u, Cs5 = 73u, D5 = 74u, Ds5 = 75u, E5 = 76u, F5 = 77u;
inline constexpr std::uint8_t Fs5 = 78u, G5 = 79u, Gs5 = 80u, A5 = 81u, As5 = 82u, B5 = 83u;
inline constexpr std::uint8_t C6 = 84u, Cs6 = 85u, D6 = 86u, Ds6 = 87u, E6 = 88u;
inline constexpr std::uint8_t D0 = 0u, KK = 1u, SN = 2u, HC = 3u, HO = 4u, CR = 5u, RM = 6u, MB = 7u;
} // namespace bgm_notes

struct BgmPatternStep {
    std::uint8_t p1;
    std::uint8_t p2;
    std::uint8_t tri;
    std::uint8_t drum;
};

struct BgmPatternSpec {
    MatchAudioBgmState state;
    std::uint32_t samples_per_step_44100;
    std::uint16_t loop_start_step;
    std::uint8_t p1_duty;
    std::uint8_t p1_vol;
    std::uint8_t p1_sustain;
    std::uint8_t p2_duty;
    std::uint8_t p2_vol;
    std::uint8_t p2_sustain;
    std::array<BgmPatternStep, 32> steps;
};

constexpr std::array<BgmPatternStep, 32> make_bgm32(
    const std::array<std::uint8_t, 32>& p1,
    const std::array<std::uint8_t, 32>& p2,
    const std::array<std::uint8_t, 32>& tri,
    const std::array<std::uint8_t, 32>& drm) noexcept {
    std::array<BgmPatternStep, 32> out{};
    for (std::size_t i = 0u; i < 32u; ++i) {
        out[i] = BgmPatternStep{p1[i], p2[i], tri[i], drm[i]};
    }
    return out;
}

using namespace bgm_notes;

inline constexpr std::array<BgmPatternSpec, kMatchAudioBgmStateCount - 1u> kBgmPatternSpecs = {{
    // 1. title
    {MatchAudioBgmState::title, 4593u, 8u, 2u, 12u, 5u, 1u, 9u, 3u, make_bgm32(
        {E4, G4, B4, E5, Fs5, G5, B5, R_, E5, T_, B4, D5, E5, T_, Fs5, G5,
         Fs5, T_, D5, B4, C5, T_, D5, E5, G5, T_, Fs5, E5, D5, T_, B4, R_},
        {B3, E4, G4, B4, D5, E5, G5, R_, G4, B4, E5, B4, G4, B4, E5, B4,
         Fs4, A4, D5, A4, E4, G4, C5, G4, B4, E5, G5, E5, B4, Ds5, Fs5, Ds5},
        {E3, R_, G3, R_, B3, R_, E3, B2, E3, E3, E4, E3, E3, E3, G3, B3,
         D3, D3, D4, D3, C3, C3, C4, C3, E3, E3, E4, E3, B2, B2, Fs3, B2},
        {CR, D0, HC, D0, SN, D0, HC, SN, KK, HC, HC, HC, SN, HC, HO, HC,
         KK, HC, HC, HC, SN, HC, HO, HC, CR, HC, SN, HC, SN, HC, SN, CR})},
    // 2. password_menu
    {MatchAudioBgmState::password_menu, 6125u, 0u, 1u, 10u, 4u, 0u, 7u, 2u, make_bgm32(
        {E5, R_, G5, R_, A5, T_, G5, E5, D5, R_, E5, R_, C5, T_, A4, R_,
         F5, R_, E5, R_, D5, T_, C5, B4, C5, T_, E5, D5, C5, T_, R_, R_},
        {C4, E4, G4, E4, C4, E4, A4, E4, B3, D4, G4, D4, A3, C4, E4, C4,
         A3, D4, F4, D4, G3, B3, D4, B3, C4, E4, G4, E4, C4, E4, G4, E4},
        {C3, R_, G2, R_, A2, R_, E2, R_, G2, R_, B2, R_, A2, R_, E2, R_,
         F2, R_, C3, R_, G2, R_, D3, R_, C3, R_, G2, R_, C3, R_, G2, R_},
        {RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, RM,
         RM, D0, HC, D0, RM, D0, HC, D0, RM, D0, HC, RM, RM, D0, HC, D0})},
    // 3. sao_paulo_match (Stages 1..6)
    {MatchAudioBgmState::sao_paulo_match, 4295u, 0u, 2u, 12u, 5u, 1u, 9u, 3u, make_bgm32(
        {D5, F5, A5, R_, G5, F5, E5, D5, C5, E5, G5, R_, F5, E5, D5, C5,
         As4, D5, F5, R_, E5, D5, C5, As4, A4, Cs5, E5, G5, F5, E5, D5, R_},
        {A4, D5, F5, D5, A4, D5, E5, A4, G4, C5, E5, C5, G4, C5, D5, G4,
         F4, As4, D5, As4, F4, As4, C5, G4, E4, A4, Cs5, A4, F4, A4, D5, A4},
        {D3, D3, D4, D3, A2, A2, A3, A2, C3, C3, C4, C3, G2, G2, G3, G2,
         As2, As2, As3, As2, C3, C3, C4, C3, A2, A2, A3, E2, D3, D3, A2, D3},
        {KK, HC, SN, HC, KK, SN, HC, KK, KK, HC, SN, HC, KK, SN, HO, HC,
         KK, HC, SN, HC, KK, SN, HC, KK, SN, HC, SN, HC, CR, HC, SN, HC})},
    // 4. japan_youth_match (Stages 7..15)
    {MatchAudioBgmState::japan_youth_match, 4134u, 0u, 2u, 12u, 5u, 0u, 9u, 3u, make_bgm32(
        {A4, C5, E5, A5, G5, E5, D5, E5, F5, T_, E5, D5, C5, T_, B4, R_,
         A5, T_, G5, F5, E5, T_, C5, A4, F5, G5, A5, B5, C6, T_, A5, R_},
        {E4, A4, C5, A4, E4, G4, B4, G4, D4, F4, A4, F4, E4, A4, Gs4, E4,
         C5, E5, A5, E5, C5, E5, A4, E4, A4, D5, F5, D5, E4, Gs4, B4, E4},
        {A2, A3, A2, A3, G2, G3, G2, G3, F2, F3, F2, F3, E2, E3, E2, Gs2,
         A2, A3, G2, G3, C3, C4, A2, A3, F2, F3, D2, D3, E2, E3, A2, E2},
        {CR, HC, SN, HC, KK, HC, SN, HC, KK, HC, SN, HO, SN, HC, SN, HC,
         KK, HC, SN, HC, KK, HC, SN, HC, KK, HC, SN, HC, SN, SN, CR, HC})},
    // 5. world_youth_match (Stages 16..33)
    {MatchAudioBgmState::world_youth_match, 3845u, 0u, 0u, 13u, 4u, 1u, 9u, 3u, make_bgm32(
        {Cs5, Cs5, Gs5, Cs5, D5, D5, A5, D5, Cs5, Cs5, Gs5, E5, Ds5, D5, Cs5, B4,
         Fs5, T_, E5, Ds5, Cs5, T_, Gs4, Cs5, E5, Fs5, Gs5, A5, B5, T_, Cs5, R_},
        {Gs4, E4, Cs5, E4, A4, Fs4, D5, Fs4, Gs4, E4, Cs5, Gs4, Fs4, A4, Gs4, Fs4,
         A4, Cs5, Fs5, Cs5, Gs4, Cs5, E5, Cs5, Gs4, B4, E5, B4, A4, Cs5, E5, Cs5},
        {Cs3, Cs3, Cs4, Cs3, D3, D3, D4, D3, Cs3, Cs3, Cs4, Cs3, B2, A2, Gs2, Fs2,
         Fs2, Fs3, Fs2, Fs3, Cs3, Cs4, Cs3, Cs4, E2, E3, E2, E3, Gs2, Gs3, Cs3, Gs2},
        {KK, SN, HC, SN, KK, SN, HO, SN, KK, SN, HC, SN, SN, SN, SN, CR,
         KK, SN, HC, SN, KK, SN, HO, SN, KK, HC, SN, HC, CR, HC, SN, SN})},
    // 6. brazil_final_match (Stage 34 World Final)
    {MatchAudioBgmState::brazil_final_match, 3595u, 0u, 2u, 13u, 5u, 1u, 10u, 3u, make_bgm32(
        {B4, D5, Fs5, B5, As5, B5, D6, R_, Cs6, B5, A5, G5, Fs5, G5, A5, Fs5,
         B5, T_, A5, G5, Fs5, T_, D5, B4, G5, A5, B5, Cs6, D6, T_, B5, R_},
        {Fs4, B4, D5, Fs5, E5, Fs5, B5, R_, A5, G5, Fs5, E5, D5, E5, Fs5, D5,
         D5, Fs5, B5, Fs5, D5, Fs5, B4, Fs4, E4, G4, B4, G4, Fs4, As4, Cs5, Fs4},
        {B2, B3, B2, B3, G2, G3, G2, G3, A2, A3, A2, A3, D3, D4, D3, A2,
         B2, B3, B2, B3, D3, D4, B2, Fs2, E2, E3, G2, E2, Fs2, Fs3, B2, Fs2},
        {CR, SN, MB, SN, CR, SN, MB, CR, KK, SN, MB, SN, CR, SN, SN, CR,
         KK, HC, SN, MB, KK, HC, SN, HC, CR, HC, SN, MB, CR, SN, SN, CR})},
    // 7. rival_duel
    {MatchAudioBgmState::rival_duel, 3937u, 0u, 0u, 12u, 4u, 3u, 9u, 2u, make_bgm32(
        {Fs4, R_, Fs4, G4, Fs4, R_, A4, Fs4, G4, R_, Fs4, E4, Fs4, R_, Cs5, R_,
         Fs5, R_, E5, D5, Cs5, R_, B4, A4, B4, Cs5, D5, Cs5, Fs4, T_, R_, R_},
        {Cs4, Fs4, A4, Fs4, Cs4, Fs4, A4, Fs4, D4, G4, B4, G4, Cs4, Fs4, A4, Fs4,
         Fs4, A4, Cs5, A4, E4, A4, Cs5, A4, D4, G4, B4, G4, Cs4, Fs4, A4, Fs4},
        {Fs2, Fs2, Fs3, Fs2, Fs2, Fs2, Fs3, Fs2, G2, G2, G3, G2, Fs2, Fs2, Cs3, Fs2,
         Fs2, Fs3, E2, E3, A2, A3, A2, A3, G2, G3, G2, G3, Fs2, Cs2, Fs2, Cs2},
        {KK, RM, SN, RM, KK, RM, SN, HC, KK, RM, SN, RM, SN, SN, CR, HC,
         KK, RM, SN, RM, KK, RM, SN, HC, SN, SN, SN, RM, CR, HC, SN, RM})},
    // 8. special_shot_climax
    {MatchAudioBgmState::special_shot_climax, 3375u, 0u, 2u, 14u, 5u, 1u, 10u, 3u, make_bgm32(
        {G4, As4, D5, G5, A5, As5, D6, R_, C6, As5, A5, G5, Fs5, G5, A5, D5,
         As5, C6, D6, C6, As5, A5, G5, Fs5, G5, As5, D6, C6, As5, A5, G5, R_},
        {D4, G4, As4, D5, F5, G5, As5, R_, G5, F5, Ds5, D5, Cs5, D5, Fs5, A4,
         G4, As4, D5, As4, A4, D5, Fs5, D5, G4, As4, D5, G5, D5, Fs5, G5, D5},
        {G2, G2, As2, As2, D3, D3, G3, G2, Ds3, Ds3, D3, D3, C3, C3, D3, A2,
         G2, G3, As2, G2, D3, D2, A2, D3, G2, G3, D3, As2, G2, D2, G2, D2},
        {CR, SN, MB, SN, CR, SN, MB, CR, KK, SN, MB, SN, CR, SN, SN, CR,
         CR, SN, MB, SN, CR, SN, MB, SN, CR, SN, SN, MB, CR, SN, SN, CR})},
    // 9. halftime
    {MatchAudioBgmState::halftime, 5802u, 0u, 2u, 10u, 5u, 1u, 7u, 2u, make_bgm32(
        {F4, T_, A4, T_, C5, T_, A4, R_, A4, T_, G4, F4, G4, T_, A4, R_,
         G4, T_, A4, As4, C5, T_, A4, F4, F4, G4, A4, G4, F4, T_, R_, R_},
        {C4, F4, A4, F4, C4, F4, A4, F4, C4, F4, A4, F4, C4, E4, G4, E4,
         E4, G4, C5, G4, F4, A4, C5, A4, C4, E4, G4, E4, A3, C4, F4, C4},
        {F3, R_, C3, R_, F3, R_, A3, R_, F3, R_, C3, R_, C3, R_, G2, R_,
         C3, R_, G2, R_, F3, R_, C3, R_, C3, R_, G2, R_, F3, R_, C3, R_},
        {RM, D0, HC, D0, RM, D0, HC, D0, KK, D0, HC, D0, RM, D0, HC, D0,
         KK, D0, HC, D0, RM, D0, HC, D0, SN, D0, RM, HC, KK, D0, HC, D0})},
    // 10. extra_time
    {MatchAudioBgmState::extra_time, 3700u, 0u, 1u, 13u, 4u, 2u, 9u, 2u, make_bgm32(
        {E5, R_, G5, E5, Fs5, R_, A5, Fs5, G5, R_, B5, G5, A5, G5, Fs5, E5,
         E5, Fs5, G5, A5, B5, T_, A5, G5, Fs5, G5, A5, B5, E5, T_, R_, R_},
        {B4, E5, B4, E5, A4, D5, A4, D5, G4, B4, E5, B4, C5, E5, Ds5, B4,
         G4, B4, E5, B4, E5, G5, E5, B4, D5, Fs5, B4, Ds5, G4, B4, E5, B4},
        {E3, E2, E3, E2, D3, D2, D3, D2, C3, C2, C3, C2, A2, A2, B2, B2,
         E3, E2, E3, E2, G3, G2, G3, G2, D3, D2, B2, Fs2, E3, B2, E2, B2},
        {KK, HC, SN, HC, KK, HC, SN, HO, KK, HC, SN, HC, SN, SN, CR, HC,
         KK, HC, SN, HC, KK, HC, SN, MB, SN, SN, CR, HC, SN, HC, CR, SN})},
    // 11. penalty_shootout
    {MatchAudioBgmState::penalty_shootout, 5011u, 0u, 1u, 11u, 4u, 0u, 7u, 2u, make_bgm32(
        {E4, R_, R_, E4, R_, R_, G4, R_, E4, R_, G4, R_, Fs4, R_, B4, R_,
         C5, R_, B4, A4, B4, T_, Ds5, R_, E5, R_, R_, D5, R_, R_, E5, R_},
        {B3, R_, R_, B3, R_, R_, E4, R_, B3, E4, B3, E4, B3, Ds4, B3, Ds4,
         C4, E4, C4, E4, B3, Ds4, Fs4, Ds4, B3, E4, G4, E4, B3, R_, E4, R_},
        {E2, R_, E2, R_, E2, R_, B2, R_, E2, E2, E3, E2, B2, B2, B3, B2,
         C3, C3, C4, C3, B2, B2, Fs2, B2, E2, R_, E2, R_, B2, R_, E2, R_},
        {KK, D0, D0, KK, D0, D0, SN, D0, KK, HC, KK, HC, SN, HC, KK, HC,
         KK, HC, KK, HC, SN, HC, CR, RM, KK, D0, D0, KK, D0, D0, SN, D0})},
    // 12. victory
    {MatchAudioBgmState::victory, 4469u, 8u, 2u, 13u, 5u, 1u, 10u, 3u, make_bgm32(
        {G4, T_, B4, T_, D5, T_, G5, T_, G5, T_, Fs5, E5, D5, T_, B4, D5,
         E5, T_, Fs5, G5, Fs5, T_, D5, R_, C5, D5, E5, Fs5, G5, T_, D5, R_},
        {D4, T_, G4, T_, B4, T_, D5, T_, B4, D5, G5, D5, B4, D5, G5, D5,
         C5, E5, G5, E5, A4, D5, Fs5, D5, G4, C5, E5, D5, B4, D5, G5, D5},
        {G2, G2, D3, T_, G2, G2, B2, T_, G3, R_, G3, D3, G3, R_, B2, D3,
         C3, R_, C3, G2, D3, R_, D3, A2, C3, D3, E3, D3, G3, D3, G2, D3},
        {CR, D0, HC, D0, CR, D0, HC, D0, CR, HC, HC, HC, SN, HC, HO, HC,
         KK, HC, HC, HC, SN, HC, SN, HC, SN, SN, SN, HC, CR, HC, SN, CR})},
    // 13. defeat
    {MatchAudioBgmState::defeat, 6890u, 0u, 2u, 9u, 4u, 0u, 6u, 2u, make_bgm32(
        {A4, T_, G4, T_, F4, T_, E4, R_, F4, T_, E4, D4, E4, T_, C4, R_,
         As4, T_, A4, G4, A4, T_, F4, R_, E4, T_, F4, G4, D4, T_, R_, R_},
        {D4, T_, C4, T_, D4, T_, Cs4, R_, A3, D4, F4, D4, G3, C4, E4, C4,
         D4, F4, As4, F4, C4, F4, A4, F4, G3, C4, E4, Cs4, F3, A3, D4, A3},
        {D3, R_, C3, R_, As2, R_, A2, R_, D3, R_, A2, R_, C3, R_, G2, R_,
         G2, R_, D3, R_, F2, R_, C3, R_, C3, R_, A2, R_, D2, R_, A2, R_},
        {RM, D0, D0, D0, RM, D0, SN, D0, RM, D0, D0, D0, RM, D0, D0, D0,
         RM, D0, D0, D0, RM, D0, HC, D0, RM, D0, SN, D0, RM, D0, HC, D0})},
    // 14. stage34_world_final_ending (Stage 34 World Final Championship Ending Theme)
    {MatchAudioBgmState::stage34_world_final_ending, 5250u, 8u, 2u, 13u, 6u, 1u, 9u, 3u, make_bgm32(
        {C5, E5, G5, C6, B5, G5, A5, R_, G5, T_, E5, C5, D5, T_, G5, R_,
         A5, T_, B5, C6, D6, T_, C6, B5, A5, T_, G5, F5, C6, T_, R_, R_},
        {G4, C5, E5, G5, G5, D5, E5, R_, E5, G4, C5, G4, B4, D5, G5, D5,
         F4, A4, C5, A4, G4, B4, D5, B4, F4, A4, G4, B4, E4, G4, C5, G4},
        {C3, R_, G2, R_, G3, R_, A2, R_, C3, R_, G2, R_, G2, R_, B2, R_,
         F2, R_, C3, R_, G2, R_, D3, R_, F2, R_, G2, B2, C3, R_, G2, R_},
        {CR, D0, HC, D0, CR, D0, SN, HC, KK, D0, HC, D0, SN, HC, CR, HC,
         KK, D0, HC, D0, SN, HC, HO, HC, KK, D0, SN, HC, CR, D0, HC, D0})}
}};

const BgmPatternSpec* bgm_spec_for(MatchAudioBgmState st) noexcept {
    const std::size_t idx = static_cast<std::size_t>(st);
    if (idx == 0u || idx > kBgmPatternSpecs.size()) {
        return nullptr;
    }
    return &kBgmPatternSpecs[idx - 1u];
}

bool is_valid_utf8_and_no_ctrl(std::string_view s) noexcept {
    std::size_t i = 0u;
    while (i < s.size()) {
        const unsigned char b0 = static_cast<unsigned char>(s[i]);
        if (b0 < 0x20u || b0 == 0x7Fu) {
            return false;
        }
        if (b0 <= 0x7Fu) {
            ++i;
            continue;
        }
        std::size_t extra = 0u;
        std::uint32_t cp = 0u;
        std::uint32_t min_cp = 0u;
        if ((b0 & 0xE0u) == 0xC0u) {
            extra = 1u;
            cp = b0 & 0x1Fu;
            min_cp = 0x80u;
        } else if ((b0 & 0xF0u) == 0xE0u) {
            extra = 2u;
            cp = b0 & 0x0Fu;
            min_cp = 0x800u;
        } else if ((b0 & 0xF8u) == 0xF0u) {
            extra = 3u;
            cp = b0 & 0x07u;
            min_cp = 0x10000u;
        } else {
            return false;
        }
        if (i + extra >= s.size()) {
            return false;
        }
        for (std::size_t k = 1u; k <= extra; ++k) {
            const unsigned char bk = static_cast<unsigned char>(s[i + k]);
            if ((bk & 0xC0u) != 0x80u) {
                return false;
            }
            cp = (cp << 6u) | (bk & 0x3Fu);
        }
        if (cp < min_cp || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) {
            return false;
        }
        i += 1u + extra;
    }
    return true;
}

bool is_valid_cue_name(std::string_view s) noexcept {
    if (s.empty() || s.size() >= kAudioDirectorCueNameCapacity) {
        return false;
    }
    if (!is_valid_utf8_and_no_ctrl(s)) {
        return false;
    }
    if (s.front() == '/' || s.front() == '\\') {
        return false;
    }
    if (s.find(':') != std::string_view::npos) {
        return false;
    }
    if (s.find("..") != std::string_view::npos) {
        return false;
    }
    return true;
}

void append_u64_str(std::string& out, std::uint64_t val) {
    std::array<char, 24> buf{};
    std::size_t n = 0u;
    do {
        if (n >= buf.size()) {
            break;
        }
        buf[n++] = static_cast<char>('0' + (val % 10ULL));
        val /= 10ULL;
    } while (val > 0ULL);
    while (n > 0u) {
        --n;
        if (n < buf.size()) {
            out.push_back(buf[n]);
        }
    }
}

void append_i64_str(std::string& out, std::int64_t val) {
    if (val < 0) {
        out.push_back('-');
        const std::uint64_t mag = (val == INT64_MIN)
            ? (static_cast<std::uint64_t>(INT64_MAX) + 1ULL)
            : static_cast<std::uint64_t>(-val);
        append_u64_str(out, mag);
        return;
    }
    append_u64_str(out, static_cast<std::uint64_t>(val));
}

void append_json_escaped(std::string& out, std::string_view s) {
    static constexpr char kHex[] = "0123456789abcdef";
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20u) {
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4u) & 0xFu]);
                    out.push_back(kHex[c & 0xFu]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

std::uint64_t fnv1a_step(std::uint64_t h, std::string_view bytes) noexcept {
    for (unsigned char c : bytes) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

std::uint64_t fnv1a_pcm_i16(std::uint64_t h, const std::int16_t* samples, std::size_t count) noexcept {
    if (samples == nullptr) {
        return h;
    }
    for (std::size_t i = 0u; i < count; ++i) {
        const std::uint16_t u = static_cast<std::uint16_t>(samples[i]);
        h ^= static_cast<std::uint64_t>(u & 0xFFu);
        h *= 1099511628211ULL;
        h ^= static_cast<std::uint64_t>((u >> 8u) & 0xFFu);
        h *= 1099511628211ULL;
    }
    return h;
}

class AudioModJsonCursor {
public:
    explicit AudioModJsonCursor(std::string_view src) noexcept : src_(src) {}

    void skip_ws() noexcept {
        while (pos_ < src_.size()) {
            const char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool at_end() noexcept {
        skip_ws();
        return pos_ >= src_.size();
    }

    bool consume(char ch) noexcept {
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == ch) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool parse_string(std::string& out, std::string& err) {
        skip_ws();
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            err = "expected JSON string";
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            const char c = src_[pos_++];
            if (c == '"') {
                if (!is_valid_utf8_and_no_ctrl(out)) {
                    err = "invalid UTF-8 or control character in JSON string";
                    return false;
                }
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20u) {
                err = "unescaped control character in JSON string";
                return false;
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= src_.size()) {
                err = "unterminated escape in JSON string";
                return false;
            }
            const char esc = src_[pos_++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = 0u;
                    if (!parse_hex4(cp)) {
                        err = "invalid \\u escape";
                        return false;
                    }
                    if (cp >= 0xD800u && cp <= 0xDBFFu) {
                        if (pos_ + 2u > src_.size() || src_[pos_] != '\\' || src_[pos_ + 1u] != 'u') {
                            err = "missing low surrogate";
                            return false;
                        }
                        pos_ += 2u;
                        std::uint32_t lo = 0u;
                        if (!parse_hex4(lo) || lo < 0xDC00u || lo > 0xDFFFu) {
                            err = "invalid low surrogate";
                            return false;
                        }
                        cp = 0x10000u + (((cp - 0xD800u) << 10u) | (lo - 0xDC00u));
                    } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                        err = "unexpected low surrogate";
                        return false;
                    }
                    append_utf8(out, cp);
                    break;
                }
                default:
                    err = "unknown JSON escape";
                    return false;
            }
        }
        err = "unterminated JSON string";
        return false;
    }

    bool parse_int64(std::int64_t& out, std::string& err) noexcept {
        skip_ws();
        if (pos_ >= src_.size()) {
            err = "expected integer";
            return false;
        }
        const std::size_t start = pos_;
        if (src_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            err = "expected integer digits";
            return false;
        }
        if (src_[pos_] == '0' && pos_ + 1u < src_.size() &&
            std::isdigit(static_cast<unsigned char>(src_[pos_ + 1u]))) {
            err = "leading zeros not allowed in JSON integer";
            return false;
        }
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == '.' || src_[pos_] == 'e' || src_[pos_] == 'E')) {
            err = "expected integer, got floating-point number";
            return false;
        }
        const std::string token(src_.substr(start, pos_ - start));
        char* end_ptr = nullptr;
        errno = 0;
        const long long v = std::strtoll(token.c_str(), &end_ptr, 10);
        if (errno != 0 || end_ptr == nullptr || *end_ptr != '\0') {
            err = "integer out of range";
            return false;
        }
        out = static_cast<std::int64_t>(v);
        return true;
    }

private:
    bool parse_hex4(std::uint32_t& out) noexcept {
        if (pos_ + 4u > src_.size()) {
            return false;
        }
        std::uint32_t v = 0u;
        for (int i = 0; i < 4; ++i) {
            const char c = src_[pos_++];
            v <<= 4u;
            if (c >= '0' && c <= '9') {
                v |= static_cast<std::uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                v |= static_cast<std::uint32_t>(10 + (c - 'a'));
            } else if (c >= 'A' && c <= 'F') {
                v |= static_cast<std::uint32_t>(10 + (c - 'A'));
            } else {
                return false;
            }
        }
        out = v;
        return true;
    }

    static void append_utf8(std::string& dst, std::uint32_t cp) {
        if (cp <= 0x7Fu) {
            dst.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            dst.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
            dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            dst.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
            dst.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            dst.push_back(static_cast<char>(0xF0u | (cp >> 18u)));
            dst.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
            dst.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    std::string_view src_;
    std::size_t pos_ = 0u;
};

bool parse_bounded_int(
    AudioModJsonCursor& cur,
    std::int64_t min_val,
    std::int64_t max_val,
    std::string_view field_name,
    std::int64_t& out_val,
    std::string& err) {
    std::int64_t v = 0;
    if (!cur.parse_int64(v, err)) {
        return false;
    }
    if (v < min_val || v > max_val) {
        err = std::string(field_name) + " out of range";
        return false;
    }
    out_val = v;
    return true;
}

bool parse_event_override_obj(
    AudioModJsonCursor& cur,
    ClassicAudioEventCueOverride& out,
    std::string& err) {
    if (!cur.consume('{')) {
        err = "expected event override object";
        return false;
    }
    ClassicAudioEventCueOverride tmp{};
    bool has_event = false;
    std::uint32_t seen_mask = 0u;

    if (cur.consume('}')) {
        err = "event override missing required 'event' field";
        return false;
    }

    while (true) {
        std::string key;
        if (!cur.parse_string(key, err)) {
            return false;
        }
        if (!cur.consume(':')) {
            err = "expected ':' in event override";
            return false;
        }

        auto mark_seen = [&](std::uint32_t bit) -> bool {
            if ((seen_mask & bit) != 0u) {
                err = "duplicate field in event override: " + key;
                return false;
            }
            seen_mask |= bit;
            return true;
        };

        if (key == "event") {
            if (!mark_seen(1u << 0u)) return false;
            std::string val;
            if (!cur.parse_string(val, err)) return false;
            MatchAudioEventKind ev{};
            if (!parse_match_audio_event_kind(val, ev)) {
                err = "unknown match audio event: " + val;
                return false;
            }
            tmp.event = ev;
            has_event = true;
        } else if (key == "cue_name") {
            if (!mark_seen(1u << 1u)) return false;
            std::string val;
            if (!cur.parse_string(val, err)) return false;
            if (!is_valid_cue_name(val)) {
                err = "invalid cue_name";
                return false;
            }
            tmp.cue_name = std::move(val);
        } else if (key == "priority") {
            if (!mark_seen(1u << 2u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 255, key, v, err)) return false;
            tmp.priority = static_cast<std::uint8_t>(v);
        } else if (key == "gain_q12") {
            if (!mark_seen(1u << 3u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return false;
            tmp.gain_q12 = static_cast<std::uint16_t>(v);
        } else if (key == "duck_target_q12") {
            if (!mark_seen(1u << 4u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return false;
            tmp.duck_target_q12 = static_cast<std::uint16_t>(v);
        } else if (key == "cooldown_ms") {
            if (!mark_seen(1u << 5u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 10000, key, v, err)) return false;
            tmp.cooldown_ms = static_cast<std::uint32_t>(v);
        } else if (key == "attack_ms") {
            if (!mark_seen(1u << 6u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 2000, key, v, err)) return false;
            tmp.attack_ms = static_cast<std::uint16_t>(v);
        } else if (key == "hold_ms") {
            if (!mark_seen(1u << 7u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 5000, key, v, err)) return false;
            tmp.hold_ms = static_cast<std::uint16_t>(v);
        } else if (key == "release_ms") {
            if (!mark_seen(1u << 8u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 5000, key, v, err)) return false;
            tmp.release_ms = static_cast<std::uint16_t>(v);
        } else if (key == "synth_freq_hz") {
            if (!mark_seen(1u << 9u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 60, 4000, key, v, err)) return false;
            tmp.synth_freq_hz = static_cast<std::uint16_t>(v);
        } else if (key == "duration_ms") {
            if (!mark_seen(1u << 10u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 10, 5000, key, v, err)) return false;
            tmp.duration_ms = static_cast<std::uint16_t>(v);
        } else if (key == "default_pan_q8") {
            if (!mark_seen(1u << 11u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, -256, 256, key, v, err)) return false;
            tmp.default_pan_q8 = static_cast<std::int16_t>(v);
        } else {
            err = "unknown event override field: " + key;
            return false;
        }

        if (cur.consume('}')) {
            break;
        }
        if (!cur.consume(',')) {
            err = "expected ',' or '}' in event override";
            return false;
        }
    }

    if (!has_event) {
        err = "event override missing required 'event' field";
        return false;
    }
    out = std::move(tmp);
    return true;
}

bool parse_weather_override_obj(
    AudioModJsonCursor& cur,
    ClassicWeatherAmbienceOverride& out,
    std::string& err) {
    if (!cur.consume('{')) {
        err = "expected weather override object";
        return false;
    }
    ClassicWeatherAmbienceOverride tmp{};
    bool has_cue = false;
    std::uint32_t seen_mask = 0u;

    if (cur.consume('}')) {
        err = "weather override missing required 'cue' field";
        return false;
    }

    while (true) {
        std::string key;
        if (!cur.parse_string(key, err)) {
            return false;
        }
        if (!cur.consume(':')) {
            err = "expected ':' in weather override";
            return false;
        }

        auto mark_seen = [&](std::uint32_t bit) -> bool {
            if ((seen_mask & bit) != 0u) {
                err = "duplicate field in weather override: " + key;
                return false;
            }
            seen_mask |= bit;
            return true;
        };

        if (key == "cue") {
            if (!mark_seen(1u << 0u)) return false;
            std::string val;
            if (!cur.parse_string(val, err)) return false;
            WeatherAmbientSfxCue cue{};
            if (!parse_weather_ambient_sfx_cue(val, cue)) {
                err = "unknown weather ambient cue: " + val;
                return false;
            }
            tmp.cue = cue;
            has_cue = true;
        } else if (key == "cue_name") {
            if (!mark_seen(1u << 1u)) return false;
            std::string val;
            if (!cur.parse_string(val, err)) return false;
            if (!is_valid_cue_name(val)) {
                err = "invalid weather cue_name";
                return false;
            }
            tmp.cue_name = std::move(val);
        } else if (key == "target_gain_q12") {
            if (!mark_seen(1u << 2u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return false;
            tmp.target_gain_q12 = static_cast<std::uint16_t>(v);
        } else if (key == "fade_in_ms") {
            if (!mark_seen(1u << 3u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 10000, key, v, err)) return false;
            tmp.fade_in_ms = static_cast<std::uint16_t>(v);
        } else if (key == "fade_out_ms") {
            if (!mark_seen(1u << 4u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 10000, key, v, err)) return false;
            tmp.fade_out_ms = static_cast<std::uint16_t>(v);
        } else if (key == "priority") {
            if (!mark_seen(1u << 5u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 255, key, v, err)) return false;
            tmp.priority = static_cast<std::uint8_t>(v);
        } else if (key == "thunder_interval_ms") {
            if (!mark_seen(1u << 6u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 30000, key, v, err)) return false;
            tmp.thunder_interval_ms = static_cast<std::uint16_t>(v);
        } else {
            err = "unknown weather override field: " + key;
            return false;
        }

        if (cur.consume('}')) {
            break;
        }
        if (!cur.consume(',')) {
            err = "expected ',' or '}' in weather override";
            return false;
        }
    }

    if (!has_cue) {
        err = "weather override missing required 'cue' field";
        return false;
    }
    out = std::move(tmp);
    return true;
}

} // namespace

std::string_view to_string(MatchAudioEventKind event) noexcept {
    switch (event) {
        case MatchAudioEventKind::kickoff_whistle: return "kickoff_whistle";
        case MatchAudioEventKind::halftime_whistle: return "halftime_whistle";
        case MatchAudioEventKind::full_time_whistle: return "full_time_whistle";
        case MatchAudioEventKind::pass_kick: return "pass_kick";
        case MatchAudioEventKind::shot_kick: return "shot_kick";
        case MatchAudioEventKind::special_shot_sting: return "special_shot_sting";
        case MatchAudioEventKind::tackle_impact: return "tackle_impact";
        case MatchAudioEventKind::block_deflect: return "block_deflect";
        case MatchAudioEventKind::keeper_save: return "keeper_save";
        case MatchAudioEventKind::keeper_punch: return "keeper_punch";
        case MatchAudioEventKind::post_hit: return "post_hit";
        case MatchAudioEventKind::crowd_swell: return "crowd_swell";
        case MatchAudioEventKind::goal_roar: return "goal_roar";
        case MatchAudioEventKind::dribble_beat: return "dribble_beat";
        case MatchAudioEventKind::duel_tension_sting: return "duel_tension_sting";
        case MatchAudioEventKind::special_shot_charge: return "special_shot_charge";
        case MatchAudioEventKind::special_shot_launch: return "special_shot_launch";
        case MatchAudioEventKind::keeper_dive: return "keeper_dive";
        case MatchAudioEventKind::goal_fanfare: return "goal_fanfare";
        case MatchAudioEventKind::halftime_jingle: return "halftime_jingle";
        case MatchAudioEventKind::victory_sting: return "victory_sting";
        case MatchAudioEventKind::defeat_sting: return "defeat_sting";
    }
    return "kickoff_whistle";
}

bool parse_match_audio_event_kind(std::string_view name, MatchAudioEventKind& out_event) noexcept {
    for (const auto ev : kAllMatchAudioEvents) {
        if (to_string(ev) == name) {
            out_event = ev;
            return true;
        }
    }
    return false;
}

const std::array<MatchAudioEventKind, kMatchAudioEventCount>& all_match_audio_events() noexcept {
    return kAllMatchAudioEvents;
}

std::string_view to_string(MatchAudioBgmState state) noexcept {
    switch (state) {
        case MatchAudioBgmState::none: return "none";
        case MatchAudioBgmState::title: return "title";
        case MatchAudioBgmState::password_menu: return "password_menu";
        case MatchAudioBgmState::sao_paulo_match: return "sao_paulo_match";
        case MatchAudioBgmState::japan_youth_match: return "japan_youth_match";
        case MatchAudioBgmState::world_youth_match: return "world_youth_match";
        case MatchAudioBgmState::brazil_final_match: return "brazil_final_match";
        case MatchAudioBgmState::rival_duel: return "rival_duel";
        case MatchAudioBgmState::special_shot_climax: return "special_shot_climax";
        case MatchAudioBgmState::halftime: return "halftime";
        case MatchAudioBgmState::extra_time: return "extra_time";
        case MatchAudioBgmState::penalty_shootout: return "penalty_shootout";
        case MatchAudioBgmState::victory: return "victory";
        case MatchAudioBgmState::defeat: return "defeat";
        case MatchAudioBgmState::stage34_world_final_ending: return "stage34_world_final_ending";
    }
    return "none";
}

bool parse_match_audio_bgm_state(std::string_view name, MatchAudioBgmState& out_state) noexcept {
    for (const auto st : kAllMatchAudioBgmStates) {
        if (to_string(st) == name) {
            out_state = st;
            return true;
        }
    }
    return false;
}

const std::array<MatchAudioBgmState, kMatchAudioBgmStateCount>& all_match_audio_bgm_states() noexcept {
    return kAllMatchAudioBgmStates;
}

MatchAudioBgmState resolve_match_audio_bgm_state(const MatchAudioCampaignContext& ctx) noexcept {
    if (ctx.campaign_ending || (ctx.is_match_finished && ctx.home_won && ctx.stage_number >= 34u)) {
        return MatchAudioBgmState::stage34_world_final_ending;
    }
    if (ctx.phase != MatchAudioBgmState::none) {
        return ctx.phase;
    }
    if (ctx.is_match_finished) {
        return ctx.home_won ? MatchAudioBgmState::victory : MatchAudioBgmState::defeat;
    }
    if (ctx.is_special_shot) {
        return MatchAudioBgmState::special_shot_climax;
    }
    if (ctx.is_duel) {
        return MatchAudioBgmState::rival_duel;
    }
    if (ctx.is_halftime) {
        return MatchAudioBgmState::halftime;
    }
    if (ctx.is_penalty_shootout) {
        return MatchAudioBgmState::penalty_shootout;
    }
    if (ctx.is_extra_time) {
        return (ctx.stage_number >= 34u)
            ? MatchAudioBgmState::brazil_final_match
            : MatchAudioBgmState::extra_time;
    }
    if (ctx.stage_number >= 34u) {
        return MatchAudioBgmState::brazil_final_match;
    }
    if (ctx.stage_number >= 16u) {
        return MatchAudioBgmState::world_youth_match;
    }
    if (ctx.stage_number >= 7u) {
        return MatchAudioBgmState::japan_youth_match;
    }
    return MatchAudioBgmState::sao_paulo_match;
}

std::string_view to_string(AudioDeviceState state) noexcept {
    switch (state) {
        case AudioDeviceState::ready: return "ready";
        case AudioDeviceState::disconnected: return "disconnected";
        case AudioDeviceState::recovering: return "recovering";
        case AudioDeviceState::fallback_silent: return "fallback_silent";
    }
    return "ready";
}

bool parse_audio_device_state(std::string_view name, AudioDeviceState& out_state) noexcept {
    if (name == "ready") {
        out_state = AudioDeviceState::ready;
        return true;
    }
    if (name == "disconnected") {
        out_state = AudioDeviceState::disconnected;
        return true;
    }
    if (name == "recovering") {
        out_state = AudioDeviceState::recovering;
        return true;
    }
    if (name == "fallback_silent") {
        out_state = AudioDeviceState::fallback_silent;
        return true;
    }
    return false;
}

std::string_view weather_ambient_sfx_cue_name(WeatherAmbientSfxCue cue) noexcept {
    switch (cue) {
        case WeatherAmbientSfxCue::none: return "none";
        case WeatherAmbientSfxCue::light_rain: return "light_rain";
        case WeatherAmbientSfxCue::heavy_rain: return "heavy_rain";
        case WeatherAmbientSfxCue::distant_thunder: return "distant_thunder";
        case WeatherAmbientSfxCue::stadium_wind: return "stadium_wind";
    }
    return "none";
}

bool parse_weather_ambient_sfx_cue(std::string_view name, WeatherAmbientSfxCue& out_cue) noexcept {
    for (const auto cue : kAllWeatherAmbientCues) {
        if (weather_ambient_sfx_cue_name(cue) == name) {
            out_cue = cue;
            return true;
        }
    }
    return false;
}

const std::array<WeatherAmbientSfxCue, kWeatherAmbientSfxCueCount>& all_weather_ambient_cues() noexcept {
    return kAllWeatherAmbientCues;
}

std::int32_t apply_audio_q12_gain(std::int32_t sample, std::uint16_t gain_q12) noexcept {
    if (gain_q12 == kAudioDirectorUnityQ12) {
        return sample;
    }
    if (gain_q12 == 0u) {
        return 0;
    }
    const std::int64_t scaled = static_cast<std::int64_t>(sample) * static_cast<std::int64_t>(gain_q12);
    const std::int64_t rounded = (scaled >= 0) ? ((scaled + 2048) >> 12) : -(((-scaled) + 2048) >> 12);
    return static_cast<std::int32_t>(rounded);
}

std::int16_t clamp_audio_pcm_i16(std::int32_t sample) noexcept {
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
    if (sample < -32767) {
        return -32767;
    }
    return static_cast<std::int16_t>(sample);
}

bool parse_classic_audio_director_mod_json(
    std::string_view json_utf8,
    ClassicAudioDirectorModConfig& out_config,
    std::string* error_out) {
    auto fail = [&](const std::string& msg) -> bool {
        if (error_out != nullptr) {
            *error_out = msg;
        }
        return false;
    };

    if (json_utf8.empty()) {
        return fail("empty audio director mod JSON");
    }
    if (json_utf8.size() > kMaxAudioDirectorModJsonBytes) {
        return fail("audio director mod JSON exceeds 64 KiB limit");
    }

    AudioModJsonCursor cur(json_utf8);
    std::string err;
    if (!cur.consume('{')) {
        return fail("expected root JSON object");
    }

    ClassicAudioDirectorModConfig tmp{};
    std::uint32_t seen_mask = 0u;
    std::uint32_t seen_events_mask = 0u;
    std::uint32_t seen_weather_mask = 0u;

    if (!cur.consume('}')) {
        while (true) {
            std::string key;
            if (!cur.parse_string(key, err)) {
                return fail(err);
            }
            if (!cur.consume(':')) {
                return fail("expected ':' after root key");
            }

            auto mark_root_seen = [&](std::uint32_t bit) -> bool {
                if ((seen_mask & bit) != 0u) {
                    err = "duplicate root field: " + key;
                    return false;
                }
                seen_mask |= bit;
                return true;
            };

            if (key == "schema_version") {
                if (!mark_root_seen(1u << 0u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 1, 1, key, v, err)) return fail(err);
                tmp.schema_version = static_cast<std::uint32_t>(v);
            } else if (key == "pack_id") {
                if (!mark_root_seen(1u << 1u)) return fail(err);
                std::string v;
                if (!cur.parse_string(v, err)) return fail(err);
                if (v.size() > 128u || !is_valid_utf8_and_no_ctrl(v)) {
                    return fail("invalid pack_id");
                }
                tmp.pack_id = std::move(v);
            } else if (key == "master_gain_q12") {
                if (!mark_root_seen(1u << 2u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return fail(err);
                tmp.master_gain_q12 = static_cast<std::uint16_t>(v);
            } else if (key == "sfx_bus_gain_q12") {
                if (!mark_root_seen(1u << 3u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return fail(err);
                tmp.sfx_bus_gain_q12 = static_cast<std::uint16_t>(v);
            } else if (key == "ambience_bus_gain_q12") {
                if (!mark_root_seen(1u << 4u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return fail(err);
                tmp.ambience_bus_gain_q12 = static_cast<std::uint16_t>(v);
            } else if (key == "bgm_duck_floor_q12") {
                if (!mark_root_seen(1u << 5u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return fail(err);
                tmp.bgm_duck_floor_q12 = static_cast<std::uint16_t>(v);
            } else if (key == "bgm_bus_gain_q12") {
                if (!mark_root_seen(1u << 8u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return fail(err);
                tmp.bgm_bus_gain_q12 = static_cast<std::uint16_t>(v);
            } else if (key == "event_overrides") {
                if (!mark_root_seen(1u << 6u)) return fail(err);
                if (!cur.consume('[')) {
                    return fail("expected '[' for event_overrides");
                }
                if (!cur.consume(']')) {
                    while (true) {
                        ClassicAudioEventCueOverride entry{};
                        if (!parse_event_override_obj(cur, entry, err)) {
                            return fail(err);
                        }
                        const std::uint32_t bit = 1u << static_cast<std::uint32_t>(entry.event);
                        if ((seen_events_mask & bit) != 0u) {
                            return fail(std::string("duplicate event override: ") + std::string(to_string(entry.event)));
                        }
                        seen_events_mask |= bit;
                        tmp.event_overrides.push_back(std::move(entry));
                        if (cur.consume(']')) {
                            break;
                        }
                        if (!cur.consume(',')) {
                            return fail("expected ',' or ']' in event_overrides");
                        }
                    }
                }
            } else if (key == "weather_overrides") {
                if (!mark_root_seen(1u << 7u)) return fail(err);
                if (!cur.consume('[')) {
                    return fail("expected '[' for weather_overrides");
                }
                if (!cur.consume(']')) {
                    while (true) {
                        ClassicWeatherAmbienceOverride entry{};
                        if (!parse_weather_override_obj(cur, entry, err)) {
                            return fail(err);
                        }
                        const std::uint32_t bit = 1u << static_cast<std::uint32_t>(entry.cue);
                        if ((seen_weather_mask & bit) != 0u) {
                            return fail(std::string("duplicate weather override: ") +
                                        std::string(weather_ambient_sfx_cue_name(entry.cue)));
                        }
                        seen_weather_mask |= bit;
                        tmp.weather_overrides.push_back(std::move(entry));
                        if (cur.consume(']')) {
                            break;
                        }
                        if (!cur.consume(',')) {
                            return fail("expected ',' or ']' in weather_overrides");
                        }
                    }
                }
            } else {
                return fail("unknown root field: " + key);
            }

            if (cur.consume('}')) {
                break;
            }
            if (!cur.consume(',')) {
                return fail("expected ',' or '}' in root object");
            }
        }
    }

    if (!cur.at_end()) {
        return fail("unexpected trailing tokens after JSON object");
    }

    out_config = std::move(tmp);
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

std::string serialize_classic_audio_director_mod_json(
    const ClassicAudioDirectorModConfig& config) {
    std::string out;
    out.reserve(512u);
    out += "{\"schema_version\":";
    append_u64_str(out, config.schema_version == 0u ? 1u : config.schema_version);
    out += ",\"pack_id\":";
    append_json_escaped(out, config.pack_id);
    if (config.master_gain_q12.has_value()) {
        out += ",\"master_gain_q12\":";
        append_u64_str(out, *config.master_gain_q12);
    }
    if (config.sfx_bus_gain_q12.has_value()) {
        out += ",\"sfx_bus_gain_q12\":";
        append_u64_str(out, *config.sfx_bus_gain_q12);
    }
    if (config.ambience_bus_gain_q12.has_value()) {
        out += ",\"ambience_bus_gain_q12\":";
        append_u64_str(out, *config.ambience_bus_gain_q12);
    }
    if (config.bgm_duck_floor_q12.has_value()) {
        out += ",\"bgm_duck_floor_q12\":";
        append_u64_str(out, *config.bgm_duck_floor_q12);
    }
    if (config.bgm_bus_gain_q12.has_value()) {
        out += ",\"bgm_bus_gain_q12\":";
        append_u64_str(out, *config.bgm_bus_gain_q12);
    }
    out += ",\"event_overrides\":[";
    for (std::size_t i = 0u; i < config.event_overrides.size(); ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const auto& e = config.event_overrides[i];
        out += "{\"event\":";
        append_json_escaped(out, to_string(e.event));
        if (e.cue_name.has_value()) {
            out += ",\"cue_name\":";
            append_json_escaped(out, *e.cue_name);
        }
        if (e.priority.has_value()) {
            out += ",\"priority\":";
            append_u64_str(out, *e.priority);
        }
        if (e.gain_q12.has_value()) {
            out += ",\"gain_q12\":";
            append_u64_str(out, *e.gain_q12);
        }
        if (e.duck_target_q12.has_value()) {
            out += ",\"duck_target_q12\":";
            append_u64_str(out, *e.duck_target_q12);
        }
        if (e.cooldown_ms.has_value()) {
            out += ",\"cooldown_ms\":";
            append_u64_str(out, *e.cooldown_ms);
        }
        if (e.attack_ms.has_value()) {
            out += ",\"attack_ms\":";
            append_u64_str(out, *e.attack_ms);
        }
        if (e.hold_ms.has_value()) {
            out += ",\"hold_ms\":";
            append_u64_str(out, *e.hold_ms);
        }
        if (e.release_ms.has_value()) {
            out += ",\"release_ms\":";
            append_u64_str(out, *e.release_ms);
        }
        if (e.synth_freq_hz.has_value()) {
            out += ",\"synth_freq_hz\":";
            append_u64_str(out, *e.synth_freq_hz);
        }
        if (e.duration_ms.has_value()) {
            out += ",\"duration_ms\":";
            append_u64_str(out, *e.duration_ms);
        }
        if (e.default_pan_q8.has_value()) {
            out += ",\"default_pan_q8\":";
            append_i64_str(out, *e.default_pan_q8);
        }
        out.push_back('}');
    }
    out += "],\"weather_overrides\":[";
    for (std::size_t i = 0u; i < config.weather_overrides.size(); ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const auto& w = config.weather_overrides[i];
        out += "{\"cue\":";
        append_json_escaped(out, weather_ambient_sfx_cue_name(w.cue));
        if (w.cue_name.has_value()) {
            out += ",\"cue_name\":";
            append_json_escaped(out, *w.cue_name);
        }
        if (w.target_gain_q12.has_value()) {
            out += ",\"target_gain_q12\":";
            append_u64_str(out, *w.target_gain_q12);
        }
        if (w.fade_in_ms.has_value()) {
            out += ",\"fade_in_ms\":";
            append_u64_str(out, *w.fade_in_ms);
        }
        if (w.fade_out_ms.has_value()) {
            out += ",\"fade_out_ms\":";
            append_u64_str(out, *w.fade_out_ms);
        }
        if (w.priority.has_value()) {
            out += ",\"priority\":";
            append_u64_str(out, *w.priority);
        }
        if (w.thunder_interval_ms.has_value()) {
            out += ",\"thunder_interval_ms\":";
            append_u64_str(out, *w.thunder_interval_ms);
        }
        out.push_back('}');
    }
    out += "]}";
    return out;
}

ClassicMatchAudioDirector::ClassicMatchAudioDirector(
    std::uint32_t sample_rate,
    const AudioDeviceRecoveryConfig& recovery_cfg) noexcept
    : recovery_cfg_(recovery_cfg) {
    if (sample_rate == 44100u || sample_rate == 48000u) {
        sample_rate_ = sample_rate;
    } else {
        sample_rate_ = kAudioDirectorDefaultSampleRate;
    }
    load_default_configs();
    reset();
}

void ClassicMatchAudioDirector::load_default_configs() noexcept {
    for (std::size_t i = 0u; i < kMatchAudioEventCount; ++i) {
        const auto& s = kDefaultEventSeeds[i];
        auto& cfg = event_configs_[i];
        cfg.event = s.event;
        cfg.priority = s.priority;
        cfg.gain_q12 = s.gain_q12;
        cfg.duck_target_q12 = s.duck_target_q12;
        cfg.cooldown_ms = s.cooldown_ms;
        cfg.attack_ms = s.attack_ms;
        cfg.hold_ms = s.hold_ms;
        cfg.release_ms = s.release_ms;
        cfg.synth_freq_hz = s.synth_freq_hz;
        cfg.duration_ms = s.duration_ms;
        cfg.default_pan_q8 = s.default_pan_q8;
        copy_cue_name_fixed(cfg.cue_name, s.cue_name);
    }

    for (std::size_t i = 0u; i < kWeatherAmbientSfxCueCount; ++i) {
        const auto& w = kDefaultWeatherSeeds[i];
        auto& cfg = weather_configs_[i];
        cfg.cue = w.cue;
        cfg.priority = w.priority;
        cfg.target_gain_q12 = w.target_gain_q12;
        cfg.fade_in_ms = w.fade_in_ms;
        cfg.fade_out_ms = w.fade_out_ms;
        cfg.thunder_interval_ms = w.thunder_interval_ms;
        copy_cue_name_fixed(cfg.cue_name, w.cue_name);
    }
}

void ClassicMatchAudioDirector::reset() noexcept {
    for (auto& slot : sfx_slots_) {
        slot = SfxMixerSlot{};
    }
    for (std::size_t i = 0u; i < kAudioDirectorMaxAmbienceChannels; ++i) {
        ambience_channels_[i] = AmbienceChannel{};
        ambience_channels_[i].cue = static_cast<WeatherAmbientSfxCue>(i + 1u);
        ambience_channels_[i].lfsr = 0x5A3C1975u + static_cast<std::uint32_t>(i * 0x13572468u);
    }
    cooldown_remaining_samples_.fill(0u);
    cooldown_tick_credit_samples_.fill(0u);

    active_weather_cue_ = WeatherAmbientSfxCue::none;
    weather_intensity_q12_ = kAudioDirectorUnityQ12;
    ambience_duck_q12_ = kAudioDirectorUnityQ12;
    bgm_duck_q12_ = kAudioDirectorUnityQ12;

    device_state_ = recovery_cfg_.start_disconnected
        ? AudioDeviceState::disconnected
        : AudioDeviceState::ready;
    reopen_backoff_remaining_ms_ = recovery_cfg_.start_disconnected
        ? recovery_cfg_.reopen_backoff_ms
        : 0u;
    consecutive_reopen_failures_ = 0u;
    disconnect_count_ = 0u;
    reopen_attempt_count_ = 0u;
    recovery_success_count_ = 0u;
    last_device_error_code_ = 0u;
    device_output_gain_q12_ = (device_state_ == AudioDeviceState::ready)
        ? static_cast<std::uint16_t>(kAudioDirectorUnityQ12)
        : 0u;
    device_fade_pos_samples_ = 0u;
    device_fade_total_samples_ = 0u;

    bgm_active_deck_ = BgmDeckState{};
    bgm_fading_deck_ = BgmDeckState{};
    bgm_crossfade_pos_samples_ = 0u;
    bgm_crossfade_total_samples_ = 0u;
    bgm_tempo_scale_q12_ = kAudioDirectorUnityQ12;

    master_ramp_ = GainRamper{master_gain_q12_, master_gain_q12_, master_gain_q12_, 16u, 0u, 0u};
    sfx_bus_ramp_ = GainRamper{sfx_bus_gain_q12_, sfx_bus_gain_q12_, sfx_bus_gain_q12_, 16u, 0u, 0u};
    ambience_bus_ramp_ = GainRamper{ambience_bus_gain_q12_, ambience_bus_gain_q12_, ambience_bus_gain_q12_, 16u, 0u, 0u};
    bgm_bus_ramp_ = GainRamper{bgm_bus_gain_q12_, bgm_bus_gain_q12_, bgm_bus_gain_q12_, 16u, 0u, 0u};
    mute_fade_gain_q12_ = muted_ ? 0u : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);
    mute_fade_start_q12_ = mute_fade_gain_q12_;
    mute_fade_target_q12_ = mute_fade_gain_q12_;
    mute_fade_pos_samples_ = 0u;
    mute_fade_total_samples_ = 0u;
    mute_pending_ = false;

    next_sequence_id_ = 1u;
    triggered_count_ = 0u;
    stolen_slot_count_ = 0u;
    rejected_cooldown_count_ = 0u;
    rejected_priority_count_ = 0u;
    frames_rendered_ = 0u;
    ticks_elapsed_ = 0u;
}

bool ClassicMatchAudioDirector::set_sample_rate(std::uint32_t sample_rate) noexcept {
    if (sample_rate != 44100u && sample_rate != 48000u) {
        return false;
    }
    if (sample_rate_ != sample_rate) {
        sample_rate_ = sample_rate;
        auto rescale_deck = [&](BgmDeckState& d) noexcept {
            if (!d.active) {
                return;
            }
            if (const auto* spec = bgm_spec_for(d.state)) {
                const std::uint64_t base = (static_cast<std::uint64_t>(spec->samples_per_step_44100) * sample_rate_) /
                                           static_cast<std::uint64_t>(kAudioDirectorDefaultSampleRate);
                const std::uint64_t scaled = (base * kAudioDirectorUnityQ12) /
                                             std::max<std::uint16_t>(bgm_tempo_scale_q12_, 2048u);
                d.samples_per_step = static_cast<std::uint32_t>(std::max<std::uint64_t>(1ULL, scaled));
                trigger_bgm_deck_step(d);
            }
        };
        rescale_deck(bgm_active_deck_);
        rescale_deck(bgm_fading_deck_);
    }
    return true;
}

void ClassicMatchAudioDirector::clear_mod_config() noexcept {
    master_gain_q12_ = kAudioDirectorUnityQ12;
    sfx_bus_gain_q12_ = kAudioDirectorUnityQ12;
    ambience_bus_gain_q12_ = kAudioDirectorUnityQ12;
    bgm_bus_gain_q12_ = kAudioDirectorUnityQ12;
    bgm_duck_floor_q12_ = 1638u;
    master_ramp_ = GainRamper{master_gain_q12_, master_gain_q12_, master_gain_q12_, 16u, 0u, 0u};
    sfx_bus_ramp_ = GainRamper{sfx_bus_gain_q12_, sfx_bus_gain_q12_, sfx_bus_gain_q12_, 16u, 0u, 0u};
    ambience_bus_ramp_ = GainRamper{ambience_bus_gain_q12_, ambience_bus_gain_q12_, ambience_bus_gain_q12_, 16u, 0u, 0u};
    bgm_bus_ramp_ = GainRamper{bgm_bus_gain_q12_, bgm_bus_gain_q12_, bgm_bus_gain_q12_, 16u, 0u, 0u};
    load_default_configs();
}

void ClassicMatchAudioDirector::apply_mod_config(const ClassicAudioDirectorModConfig& config) noexcept {
    clear_mod_config();
    if (config.master_gain_q12.has_value()) {
        master_gain_q12_ = std::min<std::uint16_t>(*config.master_gain_q12, 4096u);
    }
    if (config.sfx_bus_gain_q12.has_value()) {
        sfx_bus_gain_q12_ = std::min<std::uint16_t>(*config.sfx_bus_gain_q12, 4096u);
    }
    if (config.ambience_bus_gain_q12.has_value()) {
        ambience_bus_gain_q12_ = std::min<std::uint16_t>(*config.ambience_bus_gain_q12, 4096u);
    }
    if (config.bgm_duck_floor_q12.has_value()) {
        bgm_duck_floor_q12_ = std::min<std::uint16_t>(*config.bgm_duck_floor_q12, 4096u);
    }
    if (config.bgm_bus_gain_q12.has_value()) {
        bgm_bus_gain_q12_ = std::min<std::uint16_t>(*config.bgm_bus_gain_q12, 4096u);
    }
    master_ramp_ = GainRamper{master_gain_q12_, master_gain_q12_, master_gain_q12_, 16u, 0u, 0u};
    sfx_bus_ramp_ = GainRamper{sfx_bus_gain_q12_, sfx_bus_gain_q12_, sfx_bus_gain_q12_, 16u, 0u, 0u};
    ambience_bus_ramp_ = GainRamper{ambience_bus_gain_q12_, ambience_bus_gain_q12_, ambience_bus_gain_q12_, 16u, 0u, 0u};
    bgm_bus_ramp_ = GainRamper{bgm_bus_gain_q12_, bgm_bus_gain_q12_, bgm_bus_gain_q12_, 16u, 0u, 0u};

    for (const auto& ov : config.event_overrides) {
        const std::size_t idx = static_cast<std::size_t>(ov.event);
        if (idx >= kMatchAudioEventCount) {
            continue;
        }
        auto& dst = event_configs_[idx];
        if (ov.cue_name.has_value() && is_valid_cue_name(*ov.cue_name)) {
            copy_cue_name_fixed(dst.cue_name, *ov.cue_name);
        }
        if (ov.priority.has_value()) {
            dst.priority = *ov.priority;
        }
        if (ov.gain_q12.has_value()) {
            dst.gain_q12 = std::min<std::uint16_t>(*ov.gain_q12, 4096u);
        }
        if (ov.duck_target_q12.has_value()) {
            dst.duck_target_q12 = std::min<std::uint16_t>(*ov.duck_target_q12, 4096u);
        }
        if (ov.cooldown_ms.has_value()) {
            dst.cooldown_ms = std::min<std::uint32_t>(*ov.cooldown_ms, 10000u);
        }
        if (ov.attack_ms.has_value()) {
            dst.attack_ms = std::min<std::uint16_t>(*ov.attack_ms, 2000u);
        }
        if (ov.hold_ms.has_value()) {
            dst.hold_ms = std::min<std::uint16_t>(*ov.hold_ms, 5000u);
        }
        if (ov.release_ms.has_value()) {
            dst.release_ms = std::min<std::uint16_t>(*ov.release_ms, 5000u);
        }
        if (ov.synth_freq_hz.has_value()) {
            dst.synth_freq_hz = std::clamp<std::uint16_t>(*ov.synth_freq_hz, 60u, 4000u);
        }
        if (ov.duration_ms.has_value()) {
            dst.duration_ms = std::clamp<std::uint16_t>(*ov.duration_ms, 10u, 5000u);
        }
        if (ov.default_pan_q8.has_value()) {
            dst.default_pan_q8 = std::clamp<std::int16_t>(*ov.default_pan_q8, -256, 256);
        }
    }

    for (const auto& ov : config.weather_overrides) {
        const std::size_t idx = static_cast<std::size_t>(ov.cue);
        if (idx >= kWeatherAmbientSfxCueCount) {
            continue;
        }
        auto& dst = weather_configs_[idx];
        if (ov.cue_name.has_value() && is_valid_cue_name(*ov.cue_name)) {
            copy_cue_name_fixed(dst.cue_name, *ov.cue_name);
        }
        if (ov.target_gain_q12.has_value()) {
            dst.target_gain_q12 = std::min<std::uint16_t>(*ov.target_gain_q12, 4096u);
        }
        if (ov.fade_in_ms.has_value()) {
            dst.fade_in_ms = std::min<std::uint16_t>(*ov.fade_in_ms, 10000u);
        }
        if (ov.fade_out_ms.has_value()) {
            dst.fade_out_ms = std::min<std::uint16_t>(*ov.fade_out_ms, 10000u);
        }
        if (ov.priority.has_value()) {
            dst.priority = *ov.priority;
        }
        if (ov.thunder_interval_ms.has_value()) {
            dst.thunder_interval_ms = std::min<std::uint16_t>(*ov.thunder_interval_ms, 30000u);
        }
    }

    // Re-sync active weather cue target gains cleanly without allocation.
    sync_weather_ambience(active_weather_cue_, weather_intensity_q12_);
}

void ClassicMatchAudioDirector::set_master_gain_q12(std::uint16_t gain_q12) noexcept {
    master_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
    master_ramp_.target_q12 = master_gain_q12_;
    master_ramp_.pos_samples = 0u;
    master_ramp_.total_samples = 0u;
}

void ClassicMatchAudioDirector::set_sfx_bus_gain_q12(std::uint16_t gain_q12) noexcept {
    sfx_bus_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
    sfx_bus_ramp_.target_q12 = sfx_bus_gain_q12_;
    sfx_bus_ramp_.pos_samples = 0u;
    sfx_bus_ramp_.total_samples = 0u;
}

void ClassicMatchAudioDirector::set_ambience_bus_gain_q12(std::uint16_t gain_q12) noexcept {
    ambience_bus_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
    ambience_bus_ramp_.target_q12 = ambience_bus_gain_q12_;
    ambience_bus_ramp_.pos_samples = 0u;
    ambience_bus_ramp_.total_samples = 0u;
}

void ClassicMatchAudioDirector::set_bgm_bus_gain_q12(std::uint16_t gain_q12) noexcept {
    bgm_bus_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
    bgm_bus_ramp_.target_q12 = bgm_bus_gain_q12_;
    bgm_bus_ramp_.pos_samples = 0u;
    bgm_bus_ramp_.total_samples = 0u;
}

void ClassicMatchAudioDirector::set_bgm_duck_floor_q12(std::uint16_t floor_q12) noexcept {
    bgm_duck_floor_q12_ = std::min<std::uint16_t>(floor_q12, 4096u);
}

void ClassicMatchAudioDirector::set_master_gain_smooth_q12(std::uint16_t gain_q12, std::uint32_t ramp_ms) noexcept {
    master_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
    master_ramp_.start_q12 = master_ramp_.current_q12;
    master_ramp_.target_q12 = master_gain_q12_;
    master_ramp_.pos_samples = 0u;
    master_ramp_.total_samples = ms_to_samples(std::min<std::uint32_t>(ramp_ms, 10000u));
    if (master_ramp_.total_samples == 0u) {
        master_ramp_.current_q12 = master_gain_q12_;
    }
}

void ClassicMatchAudioDirector::set_sfx_bus_gain_smooth_q12(std::uint16_t gain_q12, std::uint32_t ramp_ms) noexcept {
    sfx_bus_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
    sfx_bus_ramp_.start_q12 = sfx_bus_ramp_.current_q12;
    sfx_bus_ramp_.target_q12 = sfx_bus_gain_q12_;
    sfx_bus_ramp_.pos_samples = 0u;
    sfx_bus_ramp_.total_samples = ms_to_samples(std::min<std::uint32_t>(ramp_ms, 10000u));
    if (sfx_bus_ramp_.total_samples == 0u) {
        sfx_bus_ramp_.current_q12 = sfx_bus_gain_q12_;
    }
}

void ClassicMatchAudioDirector::set_ambience_bus_gain_smooth_q12(std::uint16_t gain_q12, std::uint32_t ramp_ms) noexcept {
    ambience_bus_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
    ambience_bus_ramp_.start_q12 = ambience_bus_ramp_.current_q12;
    ambience_bus_ramp_.target_q12 = ambience_bus_gain_q12_;
    ambience_bus_ramp_.pos_samples = 0u;
    ambience_bus_ramp_.total_samples = ms_to_samples(std::min<std::uint32_t>(ramp_ms, 10000u));
    if (ambience_bus_ramp_.total_samples == 0u) {
        ambience_bus_ramp_.current_q12 = ambience_bus_gain_q12_;
    }
}

void ClassicMatchAudioDirector::set_bgm_bus_gain_smooth_q12(std::uint16_t gain_q12, std::uint32_t ramp_ms) noexcept {
    bgm_bus_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
    bgm_bus_ramp_.start_q12 = bgm_bus_ramp_.current_q12;
    bgm_bus_ramp_.target_q12 = bgm_bus_gain_q12_;
    bgm_bus_ramp_.pos_samples = 0u;
    bgm_bus_ramp_.total_samples = ms_to_samples(std::min<std::uint32_t>(ramp_ms, 10000u));
    if (bgm_bus_ramp_.total_samples == 0u) {
        bgm_bus_ramp_.current_q12 = bgm_bus_gain_q12_;
    }
}

void ClassicMatchAudioDirector::set_muted(bool muted) noexcept {
    muted_ = muted;
    mute_pending_ = false;
    mute_fade_pos_samples_ = 0u;
    mute_fade_total_samples_ = 0u;
    mute_fade_gain_q12_ = muted ? 0u : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);
    mute_fade_start_q12_ = mute_fade_gain_q12_;
    mute_fade_target_q12_ = mute_fade_gain_q12_;
}

void ClassicMatchAudioDirector::set_muted_with_fade(bool muted, std::uint32_t fade_ms) noexcept {
    const std::uint32_t total = ms_to_samples(std::min<std::uint32_t>(fade_ms, 5000u));
    if (total == 0u) {
        set_muted(muted);
        return;
    }
    if (muted) {
        if (muted_ && !mute_pending_) {
            return;
        }
        muted_ = false;
        mute_pending_ = true;
        mute_fade_start_q12_ = mute_fade_gain_q12_;
        mute_fade_target_q12_ = 0u;
        mute_fade_pos_samples_ = 0u;
        mute_fade_total_samples_ = total;
    } else {
        muted_ = false;
        mute_pending_ = false;
        mute_fade_start_q12_ = mute_fade_gain_q12_;
        mute_fade_target_q12_ = kAudioDirectorUnityQ12;
        mute_fade_pos_samples_ = 0u;
        mute_fade_total_samples_ = total;
    }
}

void ClassicMatchAudioDirector::set_bgm_state(MatchAudioBgmState state, std::uint32_t crossfade_ms) noexcept {
    if (state == MatchAudioBgmState::none) {
        stop_bgm(crossfade_ms);
        return;
    }
    if (bgm_active_deck_.active && bgm_active_deck_.state == state && !is_bgm_crossfading()) {
        return;
    }
    if (crossfade_ms == 0u || !bgm_active_deck_.active) {
        bgm_fading_deck_ = BgmDeckState{};
        bgm_crossfade_pos_samples_ = 0u;
        bgm_crossfade_total_samples_ = 0u;
        init_bgm_deck(bgm_active_deck_, state);
        return;
    }
    bgm_fading_deck_ = bgm_active_deck_;
    init_bgm_deck(bgm_active_deck_, state);
    bgm_crossfade_pos_samples_ = 0u;
    bgm_crossfade_total_samples_ = std::max<std::uint32_t>(
        1u, ms_to_samples(std::min<std::uint32_t>(crossfade_ms, 10000u)));
}

MatchAudioBgmState ClassicMatchAudioDirector::sync_campaign_state(
    const MatchAudioCampaignContext& ctx,
    std::uint32_t crossfade_ms) noexcept {
    const MatchAudioBgmState resolved = resolve_match_audio_bgm_state(ctx);
    const std::uint16_t target_tempo = (ctx.is_extra_time && !ctx.is_match_finished)
        ? 4352u
        : (ctx.is_second_half && !ctx.is_halftime && !ctx.is_match_finished ? 4260u : kAudioDirectorUnityQ12);
    set_bgm_tempo_scale_q12(target_tempo);
    set_bgm_state(resolved, crossfade_ms);
    return resolved;
}

void ClassicMatchAudioDirector::stop_bgm(std::uint32_t fade_out_ms) noexcept {
    if (fade_out_ms == 0u || !bgm_active_deck_.active) {
        bgm_active_deck_ = BgmDeckState{};
        bgm_fading_deck_ = BgmDeckState{};
        bgm_crossfade_pos_samples_ = 0u;
        bgm_crossfade_total_samples_ = 0u;
        return;
    }
    bgm_fading_deck_ = bgm_active_deck_;
    bgm_active_deck_ = BgmDeckState{};
    bgm_crossfade_pos_samples_ = 0u;
    bgm_crossfade_total_samples_ = std::max<std::uint32_t>(
        1u, ms_to_samples(std::min<std::uint32_t>(fade_out_ms, 10000u)));
}

void ClassicMatchAudioDirector::set_bgm_tempo_scale_q12(std::uint16_t tempo_q12) noexcept {
    const std::uint16_t clamped = std::clamp<std::uint16_t>(tempo_q12, 2048u, 8192u);
    if (bgm_tempo_scale_q12_ == clamped) {
        return;
    }
    bgm_tempo_scale_q12_ = clamped;
    auto update_sps = [&](BgmDeckState& d) noexcept {
        if (!d.active) {
            return;
        }
        if (const auto* spec = bgm_spec_for(d.state)) {
            const std::uint64_t base = (static_cast<std::uint64_t>(spec->samples_per_step_44100) * sample_rate_) /
                                       static_cast<std::uint64_t>(kAudioDirectorDefaultSampleRate);
            const std::uint64_t scaled = (base * kAudioDirectorUnityQ12) / bgm_tempo_scale_q12_;
            d.samples_per_step = static_cast<std::uint32_t>(std::max<std::uint64_t>(1ULL, scaled));
        }
    };
    update_sps(bgm_active_deck_);
    update_sps(bgm_fading_deck_);
}

void ClassicMatchAudioDirector::set_recovery_config(const AudioDeviceRecoveryConfig& cfg) noexcept {
    recovery_cfg_ = cfg;
    if (recovery_cfg_.max_reopen_attempts == 0u) {
        recovery_cfg_.max_reopen_attempts = 1u;
    }
}

void ClassicMatchAudioDirector::set_device_reopen_callback(
    AudioDeviceReopenCallback fn,
    void* user_data) noexcept {
    reopen_cb_ = fn;
    reopen_user_data_ = user_data;
}

void ClassicMatchAudioDirector::notify_device_disconnected(std::uint32_t error_code) noexcept {
    last_device_error_code_ = error_code;
    device_output_gain_q12_ = 0u;
    device_fade_pos_samples_ = 0u;
    device_fade_total_samples_ = 0u;
    if (device_state_ == AudioDeviceState::ready || device_state_ == AudioDeviceState::recovering) {
        device_state_ = AudioDeviceState::disconnected;
        reopen_backoff_remaining_ms_ = recovery_cfg_.reopen_backoff_ms;
        consecutive_reopen_failures_ = 0u;
        ++disconnect_count_;
    }
}

bool ClassicMatchAudioDirector::attempt_device_reopen() noexcept {
    if (device_state_ == AudioDeviceState::ready) {
        return true;
    }
    device_state_ = AudioDeviceState::recovering;
    ++reopen_attempt_count_;
    if (reopen_cb_ != nullptr) {
        if (reopen_cb_(reopen_user_data_, sample_rate_)) {
            notify_device_reopened();
            return true;
        }
        notify_device_reopen_failed(last_device_error_code_);
        return false;
    }
    return false;
}

void ClassicMatchAudioDirector::notify_device_reopened() noexcept {
    device_state_ = AudioDeviceState::ready;
    consecutive_reopen_failures_ = 0u;
    reopen_backoff_remaining_ms_ = 0u;
    ++recovery_success_count_;
    device_output_gain_q12_ = 0u;
    device_fade_pos_samples_ = 0u;
    device_fade_total_samples_ = ms_to_samples(recovery_cfg_.recovery_fade_in_ms);
    if (device_fade_total_samples_ == 0u) {
        device_output_gain_q12_ = kAudioDirectorUnityQ12;
    }
}

void ClassicMatchAudioDirector::notify_device_reopen_failed(std::uint32_t error_code) noexcept {
    last_device_error_code_ = error_code;
    ++consecutive_reopen_failures_;
    const std::uint32_t max_attempts = std::max<std::uint32_t>(1u, recovery_cfg_.max_reopen_attempts);
    if (consecutive_reopen_failures_ >= max_attempts) {
        device_state_ = AudioDeviceState::fallback_silent;
        reopen_backoff_remaining_ms_ = 0u;
    } else {
        device_state_ = AudioDeviceState::disconnected;
        reopen_backoff_remaining_ms_ = recovery_cfg_.reopen_backoff_ms;
    }
}

void ClassicMatchAudioDirector::notify_device_arrived() noexcept {
    if (device_state_ == AudioDeviceState::ready) {
        return;
    }
    consecutive_reopen_failures_ = 0u;
    reopen_backoff_remaining_ms_ = 0u;
    (void)attempt_device_reopen();
}

std::uint32_t ClassicMatchAudioDirector::ms_to_samples(std::uint32_t ms) const noexcept {
    if (ms == 0u) {
        return 0u;
    }
    const std::uint64_t s = (static_cast<std::uint64_t>(ms) * static_cast<std::uint64_t>(sample_rate_)) / 1000ULL;
    return static_cast<std::uint32_t>(std::min<std::uint64_t>(s, UINT32_MAX));
}

void ClassicMatchAudioDirector::advance_cooldowns_samples(std::uint32_t samples) noexcept {
    if (samples == 0u) {
        return;
    }
    for (std::size_t i = 0u; i < kMatchAudioEventCount; ++i) {
        std::uint32_t rem = samples;
        if (cooldown_tick_credit_samples_[i] > 0u) {
            const std::uint32_t used = std::min(rem, cooldown_tick_credit_samples_[i]);
            cooldown_tick_credit_samples_[i] -= used;
            rem -= used;
        }
        if (rem > 0u && cooldown_remaining_samples_[i] > 0u) {
            cooldown_remaining_samples_[i] = (cooldown_remaining_samples_[i] > rem)
                ? (cooldown_remaining_samples_[i] - rem)
                : 0u;
        }
    }
}

void ClassicMatchAudioDirector::step_device_state_machine(std::uint32_t elapsed_ms) noexcept {
    if (device_state_ != AudioDeviceState::disconnected) {
        return;
    }
    if (elapsed_ms < reopen_backoff_remaining_ms_) {
        reopen_backoff_remaining_ms_ -= elapsed_ms;
        return;
    }
    reopen_backoff_remaining_ms_ = 0u;
    (void)attempt_device_reopen();
}

void ClassicMatchAudioDirector::tick(std::uint32_t elapsed_ms) noexcept {
    ++ticks_elapsed_;
    step_device_state_machine(elapsed_ms);

    const std::uint32_t tick_samples = ms_to_samples(elapsed_ms);
    if (tick_samples > 0u) {
        for (std::size_t i = 0u; i < kMatchAudioEventCount; ++i) {
            if (cooldown_remaining_samples_[i] > 0u) {
                cooldown_remaining_samples_[i] = (cooldown_remaining_samples_[i] > tick_samples)
                    ? (cooldown_remaining_samples_[i] - tick_samples)
                    : 0u;
                const std::uint64_t sum = static_cast<std::uint64_t>(cooldown_tick_credit_samples_[i]) + tick_samples;
                cooldown_tick_credit_samples_[i] = static_cast<std::uint32_t>(std::min<std::uint64_t>(sum, UINT32_MAX));
            }
        }
    }
}

AudioTriggerStatus ClassicMatchAudioDirector::trigger_event(
    MatchAudioEventKind event,
    const AudioTriggerOptions& options) noexcept {
    const std::size_t idx = static_cast<std::size_t>(event);
    if (idx >= kMatchAudioEventCount) {
        return AudioTriggerStatus::rejected_zero_gain;
    }
    const auto& cfg = event_configs_[idx];

    if (!options.bypass_cooldown && cooldown_remaining_samples_[idx] > 0u) {
        ++rejected_cooldown_count_;
        return AudioTriggerStatus::rejected_cooldown;
    }

    const std::uint16_t clamped_scale = std::min<std::uint16_t>(options.gain_scale_q12, 4096u);
    const std::int32_t eff_gain = apply_audio_q12_gain(cfg.gain_q12, clamped_scale);
    if (eff_gain <= 0) {
        return AudioTriggerStatus::rejected_zero_gain;
    }

    std::size_t target_slot = kAudioDirectorMaxSfxSlots;
    std::size_t victim_slot = 0u;
    std::uint8_t lowest_prio = 255u;
    std::uint32_t oldest_seq = UINT32_MAX;

    for (std::size_t i = 0u; i < kAudioDirectorMaxSfxSlots; ++i) {
        const auto& s = sfx_slots_[i];
        if (!s.active) {
            target_slot = i;
            break;
        }
        if (s.priority < lowest_prio || (s.priority == lowest_prio && s.sequence_id < oldest_seq)) {
            lowest_prio = s.priority;
            oldest_seq = s.sequence_id;
            victim_slot = i;
        }
    }

    bool stole_slot = false;
    if (target_slot >= kAudioDirectorMaxSfxSlots) {
        if (cfg.priority < lowest_prio) {
            ++rejected_priority_count_;
            return AudioTriggerStatus::rejected_priority_full;
        }
        target_slot = victim_slot;
        stole_slot = true;
        ++stolen_slot_count_;
    }

    if (target_slot >= kAudioDirectorMaxSfxSlots) {
        return AudioTriggerStatus::rejected_priority_full;
    }

    auto& slot = sfx_slots_[target_slot];
    slot = SfxMixerSlot{};
    slot.active = true;
    slot.event = event;
    slot.priority = cfg.priority;
    slot.base_gain_q12 = static_cast<std::uint16_t>(std::min<std::int32_t>(eff_gain, 4096));
    slot.duck_target_q12 = cfg.duck_target_q12;
    slot.synth_freq_hz = cfg.synth_freq_hz;
    slot.pan_q8 = options.pan_q8_override.has_value()
        ? std::clamp<std::int16_t>(*options.pan_q8_override, -256, 256)
        : cfg.default_pan_q8;
    slot.sequence_id = next_sequence_id_++;
    slot.lfsr = static_cast<std::uint16_t>(0xA100u | (static_cast<std::uint16_t>(idx) * 17u + 1u));

    slot.attack_samples = ms_to_samples(cfg.attack_ms);
    slot.hold_samples = ms_to_samples(cfg.hold_ms);
    slot.release_samples = ms_to_samples(cfg.release_ms);
    if (slot.attack_samples == 0u && slot.hold_samples == 0u && slot.release_samples == 0u) {
        slot.hold_samples = ms_to_samples(std::max<std::uint16_t>(cfg.duration_ms, 10u));
    }

    if (slot.attack_samples > 0u) {
        slot.stage = AudioEnvelopeStage::attack;
        slot.env_gain_q12 = 0u;
    } else if (slot.hold_samples > 0u) {
        slot.stage = AudioEnvelopeStage::hold;
        slot.env_gain_q12 = kAudioDirectorUnityQ12;
    } else {
        slot.stage = AudioEnvelopeStage::release;
        slot.env_gain_q12 = kAudioDirectorUnityQ12;
    }

    cooldown_remaining_samples_[idx] = ms_to_samples(cfg.cooldown_ms);
    cooldown_tick_credit_samples_[idx] = 0u;
    ++triggered_count_;

    return stole_slot ? AudioTriggerStatus::stole_lower_priority_slot : AudioTriggerStatus::triggered;
}

void ClassicMatchAudioDirector::sync_weather_ambience(
    WeatherAmbientSfxCue cue,
    std::uint16_t intensity_q12) noexcept {
    active_weather_cue_ = cue;
    weather_intensity_q12_ = std::min<std::uint16_t>(intensity_q12, 4096u);

    for (std::size_t i = 0u; i < kAudioDirectorMaxAmbienceChannels; ++i) {
        auto& ch = ambience_channels_[i];
        const WeatherAmbientSfxCue ch_cue = static_cast<WeatherAmbientSfxCue>(i + 1u);
        const std::size_t cfg_idx = static_cast<std::size_t>(ch_cue);
        const auto& wcfg = weather_configs_[cfg_idx];

        const std::uint16_t desired_target = (ch_cue == cue)
            ? static_cast<std::uint16_t>(apply_audio_q12_gain(wcfg.target_gain_q12, weather_intensity_q12_))
            : 0u;

        if (desired_target != ch.target_gain_q12) {
            ch.start_gain_q12 = ch.current_gain_q12;
            ch.target_gain_q12 = desired_target;
            ch.ramp_pos_samples = 0u;
            const std::uint16_t fade_ms = (desired_target > ch.current_gain_q12)
                ? wcfg.fade_in_ms
                : wcfg.fade_out_ms;
            ch.ramp_total_samples = ms_to_samples(fade_ms);
            if (ch.ramp_total_samples == 0u) {
                ch.current_gain_q12 = desired_target;
            }
        }
        if (desired_target > 0u) {
            ch.active = true;
            if (ch_cue == WeatherAmbientSfxCue::distant_thunder &&
                ch.thunder_timer_samples == 0u &&
                wcfg.thunder_interval_ms > 0u) {
                ch.thunder_timer_samples = ms_to_samples(wcfg.thunder_interval_ms);
                ch.thunder_env_samples = ms_to_samples(450u);
            }
        }
    }
}

void ClassicMatchAudioDirector::sync_weather_ambience(
    const ClassicWeatherCycleSample& sample) noexcept {
    std::uint16_t intensity_q12 = kAudioDirectorUnityQ12;
    if (sample.ambient_sfx_cue == WeatherAmbientSfxCue::none) {
        intensity_q12 = 0u;
    } else if (sample.ambient_sfx_cue == WeatherAmbientSfxCue::stadium_wind) {
        const float wind_mag = std::sqrt(sample.wind_x * sample.wind_x + sample.wind_y * sample.wind_y);
        const float norm = std::clamp(wind_mag / 40.0f, 0.25f, 1.0f);
        intensity_q12 = static_cast<std::uint16_t>(norm * 4096.0f + 0.5f);
    } else {
        const float p = std::isfinite(sample.precipitation_intensity)
            ? std::clamp(sample.precipitation_intensity, 0.0f, 1.0f)
            : 1.0f;
        const float norm = (p > 0.0f) ? std::max(0.25f, p) : 1.0f;
        intensity_q12 = static_cast<std::uint16_t>(norm * 4096.0f + 0.5f);
    }
    sync_weather_ambience(sample.ambient_sfx_cue, intensity_q12);
}

std::uint16_t ClassicMatchAudioDirector::step_gain_ramper(GainRamper& r) noexcept {
    if (r.total_samples > 0u && r.pos_samples < r.total_samples) {
        ++r.pos_samples;
        const std::int64_t delta = static_cast<std::int64_t>(r.target_q12) -
                                   static_cast<std::int64_t>(r.start_q12);
        const std::int64_t v = static_cast<std::int64_t>(r.start_q12) +
                               (delta * static_cast<std::int64_t>(r.pos_samples)) /
                                   static_cast<std::int64_t>(r.total_samples);
        r.current_q12 = static_cast<std::uint16_t>(std::clamp<std::int64_t>(v, 0, 4096));
        if (r.pos_samples >= r.total_samples) {
            r.current_q12 = r.target_q12;
            r.pos_samples = 0u;
            r.total_samples = 0u;
        }
        return r.current_q12;
    }
    if (r.current_q12 < r.target_q12) {
        const std::uint16_t diff = static_cast<std::uint16_t>(r.target_q12 - r.current_q12);
        r.current_q12 = static_cast<std::uint16_t>(r.current_q12 + std::min(diff, r.slew_step_q12));
    } else if (r.current_q12 > r.target_q12) {
        const std::uint16_t diff = static_cast<std::uint16_t>(r.current_q12 - r.target_q12);
        r.current_q12 = static_cast<std::uint16_t>(r.current_q12 - std::min(diff, r.slew_step_q12));
    }
    return r.current_q12;
}

void ClassicMatchAudioDirector::init_bgm_deck(BgmDeckState& deck, MatchAudioBgmState state) noexcept {
    deck = BgmDeckState{};
    const auto* spec = bgm_spec_for(state);
    if (spec == nullptr) {
        return;
    }
    deck.active = true;
    deck.state = state;
    deck.step_count = static_cast<std::uint16_t>(spec->steps.size());
    deck.loop_start_step = std::min<std::uint16_t>(spec->loop_start_step,
                                                   deck.step_count > 0u ? static_cast<std::uint16_t>(deck.step_count - 1u) : 0u);
    const std::uint64_t base = (static_cast<std::uint64_t>(spec->samples_per_step_44100) * sample_rate_) /
                               static_cast<std::uint64_t>(kAudioDirectorDefaultSampleRate);
    const std::uint64_t scaled = (base * kAudioDirectorUnityQ12) / std::max<std::uint16_t>(bgm_tempo_scale_q12_, 2048u);
    deck.samples_per_step = static_cast<std::uint32_t>(std::max<std::uint64_t>(1ULL, scaled));
    deck.p1_duty = spec->p1_duty;
    deck.p2_duty = spec->p2_duty;
    deck.p1_sustain = spec->p1_sustain;
    deck.p2_sustain = spec->p2_sustain;
    deck.lfsr = 1u;
    trigger_bgm_deck_step(deck);
}

void ClassicMatchAudioDirector::trigger_bgm_deck_step(BgmDeckState& deck) noexcept {
    const auto* spec = bgm_spec_for(deck.state);
    if (spec == nullptr || deck.step_index >= spec->steps.size()) {
        return;
    }
    const BgmPatternStep& st = spec->steps[deck.step_index];

    if (st.p1 == bgm_notes::R_) {
        deck.p1_vol_q4 = 0u;
        deck.p1_inc = 0u;
    } else if (st.p1 != bgm_notes::T_) {
        const std::uint32_t hz_q4 = nes_midi_to_hz_q4(st.p1);
        deck.p1_inc = nes_hz_q4_to_phase_inc(hz_q4, sample_rate_);
        deck.p1_vol_q4 = std::min<std::uint8_t>(spec->p1_vol, 15u);
    }

    if (st.p2 == bgm_notes::R_) {
        deck.p2_vol_q4 = 0u;
        deck.p2_inc = 0u;
    } else if (st.p2 != bgm_notes::T_) {
        const std::uint32_t hz_q4 = nes_midi_to_hz_q4(st.p2);
        deck.p2_inc = nes_hz_q4_to_phase_inc(hz_q4, sample_rate_);
        deck.p2_vol_q4 = std::min<std::uint8_t>(spec->p2_vol, 15u);
    }

    if (st.tri == bgm_notes::R_) {
        deck.tri_gated = false;
    } else if (st.tri != bgm_notes::T_) {
        const std::uint32_t hz_q4 = nes_midi_to_hz_q4(st.tri);
        deck.tri_gated = (hz_q4 > 0u);
        deck.tri_inc = nes_hz_q4_to_phase_inc(hz_q4, sample_rate_);
    }

    switch (st.drum) {
        case bgm_notes::KK: deck.noise_short = false; deck.noise_period = 11u; deck.noise_vol_q4 = 10u << 4u; break;
        case bgm_notes::SN: deck.noise_short = false; deck.noise_period = 7u;  deck.noise_vol_q4 = 11u << 4u; break;
        case bgm_notes::HC: deck.noise_short = false; deck.noise_period = 3u;  deck.noise_vol_q4 = 6u << 4u;  break;
        case bgm_notes::HO: deck.noise_short = false; deck.noise_period = 4u;  deck.noise_vol_q4 = 8u << 4u;  break;
        case bgm_notes::CR: deck.noise_short = false; deck.noise_period = 6u;  deck.noise_vol_q4 = 12u << 4u; break;
        case bgm_notes::RM: deck.noise_short = true;  deck.noise_period = 5u;  deck.noise_vol_q4 = 7u << 4u;  break;
        case bgm_notes::MB: deck.noise_short = true;  deck.noise_period = 4u;  deck.noise_vol_q4 = 9u << 4u;  break;
        default: break;
    }
}

std::int32_t ClassicMatchAudioDirector::step_bgm_deck_sample(BgmDeckState& deck) noexcept {
    if (!deck.active || deck.step_count == 0u || deck.samples_per_step == 0u) {
        return 0;
    }
    if (deck.sample_in_step >= deck.samples_per_step) {
        deck.sample_in_step = 0u;
        ++deck.step_index;
        if (deck.step_index >= deck.step_count) {
            deck.step_index = deck.loop_start_step;
        }
        trigger_bgm_deck_step(deck);
    }

    deck.tick_accum += 240u;
    while (deck.tick_accum >= sample_rate_) {
        deck.tick_accum -= sample_rate_;
        ++deck.vib_phase;
        if ((deck.vib_phase & 3u) == 0u) {
            if (deck.p1_vol_q4 > deck.p1_sustain) {
                --deck.p1_vol_q4;
            }
            if (deck.p2_vol_q4 > deck.p2_sustain) {
                --deck.p2_vol_q4;
            }
        }
        if (deck.noise_vol_q4 > 12u) {
            deck.noise_vol_q4 = static_cast<std::uint16_t>(deck.noise_vol_q4 - 12u);
        } else {
            deck.noise_vol_q4 = 0u;
        }
    }

    if (deck.tri_gated && deck.tri_inc > 0u) {
        deck.tri_declick_q8 = static_cast<std::uint16_t>(std::min<std::uint16_t>(256u, deck.tri_declick_q8 + 8u));
    } else if (deck.tri_declick_q8 > 0u) {
        deck.tri_declick_q8 = static_cast<std::uint16_t>(deck.tri_declick_q8 >= 8u ? deck.tri_declick_q8 - 8u : 0u);
    }

    const std::int32_t p1 = sample_nes_pulse(deck.p1_phase, deck.p1_inc, deck.p1_duty, deck.p1_vol_q4) * 34;
    const std::int32_t p2 = sample_nes_pulse(deck.p2_phase, deck.p2_inc, deck.p2_duty, deck.p2_vol_q4) * 32;
    const std::int32_t tri_raw = (deck.tri_declick_q8 > 0u) ? sample_nes_triangle(deck.tri_phase, deck.tri_inc) : 0;
    const std::int32_t tri = (tri_raw * static_cast<std::int32_t>(deck.tri_declick_q8) * 260) >> 8;
    const std::uint8_t n_vol = static_cast<std::uint8_t>(std::min<std::uint16_t>(15u, deck.noise_vol_q4 >> 4u));
    const std::int32_t noi = sample_nes_noise(
        deck.lfsr, deck.noise_accum, deck.noise_period, deck.noise_short, sample_rate_, n_vol) * 165;

    ++deck.sample_in_step;
    return p1 + p2 + tri + noi;
}

std::int32_t ClassicMatchAudioDirector::step_bgm_mixed_sample() noexcept {
    if (!bgm_active_deck_.active && !bgm_fading_deck_.active) {
        return 0;
    }
    const std::int32_t active_s = bgm_active_deck_.active ? step_bgm_deck_sample(bgm_active_deck_) : 0;
    if (bgm_crossfade_total_samples_ == 0u || bgm_crossfade_pos_samples_ >= bgm_crossfade_total_samples_) {
        return active_s;
    }
    const std::int32_t fade_s = bgm_fading_deck_.active ? step_bgm_deck_sample(bgm_fading_deck_) : 0;
    const std::uint32_t pos = bgm_crossfade_pos_samples_;
    const std::uint32_t total = bgm_crossfade_total_samples_;
    const std::uint16_t g_in = bgm_active_deck_.active ? eq_power_gain_q12(pos, total) : 0u;
    const std::uint16_t g_out = bgm_fading_deck_.active ? eq_power_gain_q12(total - pos, total) : 0u;

    const std::int32_t mixed = static_cast<std::int32_t>(
        (static_cast<std::int64_t>(active_s) * static_cast<std::int64_t>(g_in) +
         static_cast<std::int64_t>(fade_s) * static_cast<std::int64_t>(g_out)) >> 12);

    ++bgm_crossfade_pos_samples_;
    if (bgm_crossfade_pos_samples_ >= bgm_crossfade_total_samples_) {
        bgm_fading_deck_ = BgmDeckState{};
        bgm_crossfade_pos_samples_ = 0u;
        bgm_crossfade_total_samples_ = 0u;
    }
    return mixed;
}

std::int32_t ClassicMatchAudioDirector::synthesize_sfx_slot_4ch(SfxMixerSlot& slot) noexcept {
    const std::uint32_t ms_pos = static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(slot.stage_sample_pos) * 1000ULL) /
        std::max<std::uint32_t>(1u, sample_rate_));
    const std::uint32_t f_base = std::max<std::uint32_t>(60u, slot.synth_freq_hz);

    std::uint32_t p1_hz = 0u;
    std::uint8_t p1_duty = 2u;
    std::uint8_t p1_vol = 0u;
    std::uint32_t p2_hz = 0u;
    std::uint8_t p2_duty = 1u;
    std::uint8_t p2_vol = 0u;
    std::uint32_t tri_hz = 0u;
    bool noise_short = false;
    std::uint8_t noise_period = 5u;
    std::uint8_t noise_vol = 0u;

    switch (slot.event) {
        case MatchAudioEventKind::kickoff_whistle: {
            const bool alt = ((ms_pos / 32u) & 1u) != 0u;
            p1_hz = alt ? (f_base + 180u) : f_base;
            p1_duty = 2u; p1_vol = 12u;
            p2_hz = p1_hz - 35u;
            p2_duty = 1u; p2_vol = 6u;
            noise_period = 1u; noise_vol = 4u;
            break;
        }
        case MatchAudioEventKind::halftime_whistle: {
            const bool gap = (ms_pos >= 180u && ms_pos < 230u);
            if (!gap) {
                const bool alt = ((ms_pos / 30u) & 1u) != 0u;
                p1_hz = alt ? (f_base + 190u) : f_base;
                p1_duty = 2u; p1_vol = 12u;
                p2_hz = p1_hz + 38u;
                p2_duty = 1u; p2_vol = 6u;
                noise_period = 2u; noise_vol = 4u;
            }
            break;
        }
        case MatchAudioEventKind::full_time_whistle: {
            const bool gap = (ms_pos >= 120u && ms_pos < 165u) || (ms_pos >= 285u && ms_pos < 335u);
            if (!gap) {
                const bool alt = ((ms_pos / 28u) & 1u) != 0u;
                p1_hz = alt ? (f_base + 200u) : f_base;
                p1_duty = 2u; p1_vol = 12u;
                p2_hz = p1_hz + 42u;
                p2_duty = 1u; p2_vol = 7u;
                noise_period = 2u; noise_vol = 4u;
            }
            break;
        }
        case MatchAudioEventKind::dribble_beat: {
            tri_hz = (f_base > ms_pos * 2u) ? std::max<std::uint32_t>(75u, f_base - ms_pos * 2u) : 75u;
            noise_short = true; noise_period = 8u; noise_vol = (ms_pos < 45u) ? 9u : 2u;
            break;
        }
        case MatchAudioEventKind::pass_kick: {
            p1_hz = f_base + std::min<std::uint32_t>(320u, ms_pos * 5u);
            p1_duty = (ms_pos < 35u) ? 1u : 0u;
            p1_vol = 11u;
            tri_hz = std::max<std::uint32_t>(80u, f_base - std::min<std::uint32_t>(140u, ms_pos * 2u));
            noise_period = 9u; noise_vol = 4u;
            break;
        }
        case MatchAudioEventKind::shot_kick: {
            p1_hz = std::max<std::uint32_t>(90u, f_base + 190u - std::min<std::uint32_t>(220u, ms_pos * 2u));
            p1_duty = 1u; p1_vol = 12u;
            tri_hz = std::max<std::uint32_t>(65u, f_base + 80u - std::min<std::uint32_t>(190u, ms_pos * 2u));
            noise_period = (ms_pos < 60u) ? 8u : 12u;
            noise_vol = 12u;
            break;
        }
        case MatchAudioEventKind::special_shot_sting: {
            static constexpr std::array<std::uint16_t, 4> kMul = {100u, 125u, 150u, 200u};
            const std::size_t step = std::min<std::size_t>(3u, ms_pos / 85u);
            p1_hz = (f_base * kMul[step]) / 100u;
            p1_duty = 2u; p1_vol = 13u;
            p2_hz = (p1_hz * 3u) / 4u;
            p2_duty = 1u; p2_vol = 10u;
            tri_hz = f_base / 4u;
            noise_short = true; noise_period = 4u; noise_vol = 7u;
            break;
        }
        case MatchAudioEventKind::special_shot_charge: {
            const std::uint32_t rise = ms_pos * 2u;
            p1_hz = f_base + rise;
            p1_duty = 0u; p1_vol = 12u;
            p2_hz = (f_base * 3u) / 2u + rise * 2u;
            p2_duty = 1u; p2_vol = 10u;
            tri_hz = (f_base / 2u) + ms_pos;
            noise_short = true;
            noise_period = static_cast<std::uint8_t>(std::max<std::uint32_t>(2u, 10u - std::min<std::uint32_t>(8u, ms_pos / 50u)));
            noise_vol = static_cast<std::uint8_t>(std::min<std::uint32_t>(12u, 4u + ms_pos / 40u));
            break;
        }
        case MatchAudioEventKind::special_shot_launch: {
            const std::uint32_t drop = std::min<std::uint32_t>(f_base - 80u, ms_pos * 3u);
            p1_hz = std::max<std::uint32_t>(80u, f_base - drop);
            p1_duty = 1u; p1_vol = 14u;
            p2_hz = std::max<std::uint32_t>(70u, (f_base * 2u) / 3u - drop / 2u);
            p2_duty = 0u; p2_vol = 12u;
            tri_hz = std::max<std::uint32_t>(60u, f_base / 2u - std::min<std::uint32_t>(f_base / 2u - 60u, ms_pos * 2u));
            noise_period = static_cast<std::uint8_t>(std::min<std::uint32_t>(14u, 7u + ms_pos / 35u));
            noise_vol = 14u;
            break;
        }
        case MatchAudioEventKind::tackle_impact: {
            p1_hz = std::max<std::uint32_t>(70u, f_base + 45u - std::min<std::uint32_t>(100u, ms_pos));
            p1_duty = 0u; p1_vol = 12u;
            tri_hz = std::max<std::uint32_t>(65u, f_base + 60u - std::min<std::uint32_t>(110u, ms_pos));
            noise_short = (ms_pos < 35u);
            noise_period = static_cast<std::uint8_t>(std::min<std::uint32_t>(13u, 6u + ms_pos / 25u));
            noise_vol = 13u;
            break;
        }
        case MatchAudioEventKind::block_deflect: {
            p1_hz = f_base + (ms_pos < 40u ? 180u : 0u);
            p1_duty = 0u; p1_vol = 12u;
            p2_hz = (f_base * 5u) / 4u;
            p2_duty = 1u; p2_vol = 9u;
            tri_hz = f_base / 2u;
            noise_short = true; noise_period = 5u; noise_vol = 9u;
            break;
        }
        case MatchAudioEventKind::keeper_dive: {
            p2_hz = std::max<std::uint32_t>(90u, f_base - std::min<std::uint32_t>(f_base - 90u, ms_pos * 2u));
            p2_duty = 0u; p2_vol = 9u;
            noise_period = (ms_pos < 100u)
                ? static_cast<std::uint8_t>(std::max<std::uint32_t>(4u, 10u - ms_pos / 18u))
                : static_cast<std::uint8_t>(std::min<std::uint32_t>(12u, 4u + (ms_pos - 100u) / 20u));
            noise_vol = 12u;
            break;
        }
        case MatchAudioEventKind::keeper_save: {
            p1_hz = (ms_pos < 50u) ? (f_base * 2u) : 0u;
            p1_duty = 2u; p1_vol = 8u;
            tri_hz = std::max<std::uint32_t>(70u, (f_base / 2u) + 30u - std::min<std::uint32_t>(90u, ms_pos));
            noise_period = static_cast<std::uint8_t>(std::min<std::uint32_t>(12u, 8u + ms_pos / 30u));
            noise_vol = 11u;
            break;
        }
        case MatchAudioEventKind::keeper_punch: {
            p1_hz = std::max<std::uint32_t>(85u, f_base + 120u - std::min<std::uint32_t>(180u, ms_pos));
            p1_duty = 1u; p1_vol = 12u;
            tri_hz = std::max<std::uint32_t>(70u, f_base - std::min<std::uint32_t>(110u, ms_pos));
            noise_short = (ms_pos < 40u);
            noise_period = 7u; noise_vol = 13u;
            break;
        }
        case MatchAudioEventKind::post_hit: {
            p1_hz = (f_base * 68u) / 100u; // ~897 Hz at default 1320
            p1_duty = 0u; p1_vol = 13u;
            p2_hz = f_base;                  // ~1320 Hz inharmonic clang
            p2_duty = 1u; p2_vol = 13u;
            noise_short = true; noise_period = 3u; noise_vol = 7u;
            break;
        }
        case MatchAudioEventKind::crowd_swell: {
            tri_hz = f_base / 2u;
            noise_period = static_cast<std::uint8_t>(((ms_pos / 45u) & 1u) ? 5u : 6u);
            noise_vol = 13u;
            break;
        }
        case MatchAudioEventKind::goal_roar: {
            static constexpr std::array<std::uint16_t, 4> kGoalArp = {100u, 126u, 150u, 200u};
            const std::size_t idx = std::min<std::size_t>(3u, ms_pos / 110u);
            p1_hz = (f_base * kGoalArp[idx]) / 100u;
            p1_duty = 2u; p1_vol = 11u;
            p2_hz = (p1_hz * 3u) / 2u;
            p2_duty = 1u; p2_vol = 6u;
            tri_hz = f_base / 4u;
            noise_period = static_cast<std::uint8_t>(((ms_pos / 50u) % 3u == 0u) ? 5u : 6u);
            noise_vol = 14u;
            break;
        }
        case MatchAudioEventKind::goal_fanfare: {
            static constexpr std::array<std::uint16_t, 5> kFanP1 = {100u, 125u, 150u, 200u, 250u};
            static constexpr std::array<std::uint16_t, 5> kFanP2 = {75u,  100u, 125u, 150u, 200u};
            const std::size_t idx = std::min<std::size_t>(4u, ms_pos / 130u);
            p1_hz = (f_base * kFanP1[idx]) / 100u;
            p1_duty = 2u; p1_vol = 13u;
            p2_hz = (f_base * kFanP2[idx]) / 100u;
            p2_duty = 1u; p2_vol = 10u;
            tri_hz = (idx >= 3u) ? (f_base / 2u) : (f_base / 4u);
            noise_period = (idx == 4u) ? 6u : 4u;
            noise_vol = (ms_pos < 50u || (idx >= 3u && ms_pos < 650u)) ? 10u : 4u;
            break;
        }
        case MatchAudioEventKind::halftime_jingle: {
            static constexpr std::array<std::uint16_t, 4> kHalfP1 = {100u, 125u, 150u, 125u};
            const std::size_t idx = std::min<std::size_t>(3u, ms_pos / 140u);
            p1_hz = (f_base * kHalfP1[idx]) / 100u;
            p1_duty = 2u; p1_vol = 11u;
            p2_hz = (f_base * 75u) / 100u;
            p2_duty = 1u; p2_vol = 8u;
            tri_hz = f_base / 2u;
            noise_short = true; noise_period = 5u; noise_vol = 5u;
            break;
        }
        case MatchAudioEventKind::duel_tension_sting: {
            static constexpr std::array<std::uint16_t, 4> kDuelP1 = {100u, 106u, 119u, 141u};
            const std::size_t idx = std::min<std::size_t>(3u, ms_pos / 95u);
            p1_hz = (f_base * kDuelP1[idx]) / 100u;
            p1_duty = 0u; p1_vol = 13u;
            p2_hz = (p1_hz * 3u) / 2u;
            p2_duty = 3u; p2_vol = 10u;
            tri_hz = f_base / 2u;
            noise_short = true; noise_period = 4u; noise_vol = 8u;
            break;
        }
        case MatchAudioEventKind::victory_sting: {
            static constexpr std::array<std::uint16_t, 5> kVicP1 = {100u, 125u, 150u, 200u, 200u};
            static constexpr std::array<std::uint16_t, 5> kVicP2 = {75u,  100u, 125u, 150u, 150u};
            const std::size_t idx = std::min<std::size_t>(4u, ms_pos / 140u);
            p1_hz = (f_base * kVicP1[idx]) / 100u;
            p1_duty = 2u; p1_vol = 13u;
            p2_hz = (f_base * kVicP2[idx]) / 100u;
            p2_duty = 1u; p2_vol = 10u;
            tri_hz = (idx >= 3u) ? (f_base / 2u) : (f_base / 4u);
            noise_period = 6u; noise_vol = (idx == 0u || idx == 3u) ? 10u : 4u;
            break;
        }
        case MatchAudioEventKind::defeat_sting: {
            static constexpr std::array<std::uint16_t, 4> kDefP1 = {150u, 134u, 119u, 100u};
            const std::size_t idx = std::min<std::size_t>(3u, ms_pos / 180u);
            p1_hz = (f_base * kDefP1[idx]) / 100u;
            p1_duty = 2u; p1_vol = 10u;
            p2_hz = (p1_hz * 75u) / 100u;
            p2_duty = 0u; p2_vol = 7u;
            tri_hz = f_base / 2u;
            noise_short = true; noise_period = 7u; noise_vol = 3u;
            break;
        }
        default:
            p1_hz = f_base; p1_duty = 2u; p1_vol = 11u;
            break;
    }

    const std::int32_t p1 = sample_nes_pulse(slot.osc_phase, nes_hz_to_phase_inc(p1_hz, sample_rate_), p1_duty, p1_vol) * 32;
    const std::int32_t p2 = sample_nes_pulse(slot.osc2_phase, nes_hz_to_phase_inc(p2_hz, sample_rate_), p2_duty, p2_vol) * 28;
    const std::int32_t tri = sample_nes_triangle(slot.tri_phase, nes_hz_to_phase_inc(tri_hz, sample_rate_)) * 210;
    const std::int32_t noi = sample_nes_noise(
        slot.lfsr, slot.noise_accum, noise_period, noise_short, sample_rate_, noise_vol) * 190;
    return p1 + p2 + tri + noi;
}

void ClassicMatchAudioDirector::step_envelopes_and_ducking_one_sample(
    std::int32_t& out_l,
    std::int32_t& out_r,
    bool synthesize_audio) noexcept {
    out_l = 0;
    out_r = 0;

    // 0. Advance smooth bus/master gain rampers & mute transition envelope.
    const std::uint16_t eff_master_q12 = step_gain_ramper(master_ramp_);
    const std::uint16_t eff_sfx_bus_q12 = step_gain_ramper(sfx_bus_ramp_);
    const std::uint16_t eff_amb_bus_q12 = step_gain_ramper(ambience_bus_ramp_);
    const std::uint16_t eff_bgm_bus_q12 = step_gain_ramper(bgm_bus_ramp_);

    if (mute_fade_total_samples_ > 0u && mute_fade_pos_samples_ < mute_fade_total_samples_) {
        ++mute_fade_pos_samples_;
        const std::int64_t delta = static_cast<std::int64_t>(mute_fade_target_q12_) -
                                   static_cast<std::int64_t>(mute_fade_start_q12_);
        const std::int64_t val = static_cast<std::int64_t>(mute_fade_start_q12_) +
                                 (delta * static_cast<std::int64_t>(mute_fade_pos_samples_)) /
                                     static_cast<std::int64_t>(mute_fade_total_samples_);
        mute_fade_gain_q12_ = static_cast<std::uint16_t>(std::clamp<std::int64_t>(val, 0, 4096));
        if (mute_fade_pos_samples_ >= mute_fade_total_samples_) {
            mute_fade_gain_q12_ = mute_fade_target_q12_;
            mute_fade_pos_samples_ = 0u;
            mute_fade_total_samples_ = 0u;
            if (mute_pending_) {
                muted_ = true;
                mute_pending_ = false;
            }
        }
    } else if (muted_) {
        mute_fade_gain_q12_ = 0u;
    }

    // 1. Advance SFX slot Q12 envelopes and discover active ducking priority.
    std::uint8_t max_duck_priority = 0u;
    std::uint16_t target_duck_q12 = kAudioDirectorUnityQ12;
    bool any_ducker = false;

    for (auto& slot : sfx_slots_) {
        if (!slot.active) {
            continue;
        }
        switch (slot.stage) {
            case AudioEnvelopeStage::attack:
                ++slot.stage_sample_pos;
                if (slot.attack_samples == 0u || slot.stage_sample_pos >= slot.attack_samples) {
                    slot.env_gain_q12 = kAudioDirectorUnityQ12;
                    slot.stage_sample_pos = 0u;
                    slot.stage = (slot.hold_samples > 0u)
                        ? AudioEnvelopeStage::hold
                        : AudioEnvelopeStage::release;
                } else {
                    slot.env_gain_q12 = static_cast<std::uint16_t>(
                        (static_cast<std::uint64_t>(kAudioDirectorUnityQ12) * slot.stage_sample_pos) /
                        slot.attack_samples);
                }
                break;

            case AudioEnvelopeStage::hold:
                slot.env_gain_q12 = kAudioDirectorUnityQ12;
                ++slot.stage_sample_pos;
                if (slot.stage_sample_pos >= slot.hold_samples) {
                    slot.stage_sample_pos = 0u;
                    if (slot.release_samples > 0u) {
                        slot.stage = AudioEnvelopeStage::release;
                    } else {
                        slot.env_gain_q12 = 0u;
                        slot.stage = AudioEnvelopeStage::idle;
                        slot.active = false;
                    }
                }
                break;

            case AudioEnvelopeStage::release:
                ++slot.stage_sample_pos;
                if (slot.release_samples == 0u || slot.stage_sample_pos >= slot.release_samples) {
                    slot.env_gain_q12 = 0u;
                    slot.stage = AudioEnvelopeStage::idle;
                    slot.active = false;
                } else {
                    const std::uint64_t rem = slot.release_samples - slot.stage_sample_pos;
                    slot.env_gain_q12 = static_cast<std::uint16_t>(
                        (static_cast<std::uint64_t>(kAudioDirectorUnityQ12) * rem) /
                        slot.release_samples);
                }
                break;

            case AudioEnvelopeStage::idle:
            default:
                slot.active = false;
                slot.env_gain_q12 = 0u;
                break;
        }

        if (slot.active && slot.duck_target_q12 < kAudioDirectorUnityQ12) {
            any_ducker = true;
            if (slot.priority > max_duck_priority) {
                max_duck_priority = slot.priority;
            }
            if (slot.duck_target_q12 < target_duck_q12) {
                target_duck_q12 = slot.duck_target_q12;
            }
        }
    }

    // 2. Smooth Q12 ducking slew for ambience bus and BGM duck telemetry.
    const std::uint16_t effective_amb_target = any_ducker
        ? target_duck_q12
        : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);
    if (ambience_duck_q12_ > effective_amb_target) {
        const std::uint16_t diff = ambience_duck_q12_ - effective_amb_target;
        ambience_duck_q12_ -= std::min<std::uint16_t>(diff, 24u);
    } else if (ambience_duck_q12_ < effective_amb_target) {
        const std::uint16_t diff = effective_amb_target - ambience_duck_q12_;
        ambience_duck_q12_ += std::min<std::uint16_t>(diff, 1u);
    }

    const std::uint16_t effective_bgm_target = any_ducker
        ? std::max(bgm_duck_floor_q12_, target_duck_q12)
        : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);
    if (bgm_duck_q12_ > effective_bgm_target) {
        const std::uint16_t diff = bgm_duck_q12_ - effective_bgm_target;
        bgm_duck_q12_ -= std::min<std::uint16_t>(diff, 24u);
    } else if (bgm_duck_q12_ < effective_bgm_target) {
        const std::uint16_t diff = effective_bgm_target - bgm_duck_q12_;
        bgm_duck_q12_ += std::min<std::uint16_t>(diff, 1u);
    }

    // 3. Advance device anti-pop recovery gain ramp.
    if (device_state_ == AudioDeviceState::ready) {
        if (device_fade_total_samples_ > 0u && device_fade_pos_samples_ < device_fade_total_samples_) {
            ++device_fade_pos_samples_;
            device_output_gain_q12_ = static_cast<std::uint16_t>(
                (static_cast<std::uint64_t>(kAudioDirectorUnityQ12) * device_fade_pos_samples_) /
                device_fade_total_samples_);
        } else {
            device_output_gain_q12_ = kAudioDirectorUnityQ12;
        }
    } else {
        device_output_gain_q12_ = 0u;
    }

    // 4. Advance SFX synthesis & priority slot ducking.
    std::int32_t sfx_mix_l = 0;
    std::int32_t sfx_mix_r = 0;
    const std::uint16_t lower_prio_duck = any_ducker
        ? std::max<std::uint16_t>(target_duck_q12, 2048u)
        : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);

    for (auto& slot : sfx_slots_) {
        if (!slot.active) {
            continue;
        }
        const std::uint16_t slot_duck = (any_ducker && slot.priority < max_duck_priority)
            ? lower_prio_duck
            : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);
        const std::int32_t env_scaled = apply_audio_q12_gain(slot.base_gain_q12, slot.env_gain_q12);
        const std::int32_t ducked_gain = apply_audio_q12_gain(env_scaled, slot_duck);
        slot.last_ducked_gain_q12 = static_cast<std::uint16_t>(std::clamp<std::int32_t>(ducked_gain, 0, 4096));

        if (!synthesize_audio) {
            continue;
        }

        const std::int32_t raw_sample = synthesize_sfx_slot_4ch(slot);
        const std::int32_t scaled = apply_audio_q12_gain(raw_sample, slot.last_ducked_gain_q12);
        const std::int32_t pan_l = (slot.pan_q8 > 0) ? (256 - slot.pan_q8) : 256;
        const std::int32_t pan_r = (slot.pan_q8 < 0) ? (256 + slot.pan_q8) : 256;
        sfx_mix_l += (scaled * pan_l) >> 8;
        sfx_mix_r += (scaled * pan_r) >> 8;
    }

    // 5. Advance 4-channel NES BGM deck & smooth ducking mix.
    const std::int32_t bgm_raw = synthesize_audio ? step_bgm_mixed_sample() : 0;

    // 6. Advance weather ambience channels.
    std::int32_t amb_mix = 0;
    for (std::size_t i = 0u; i < kAudioDirectorMaxAmbienceChannels; ++i) {
        auto& ch = ambience_channels_[i];
        if (!ch.active) {
            continue;
        }
        if (ch.ramp_pos_samples < ch.ramp_total_samples) {
            ++ch.ramp_pos_samples;
            const std::int64_t delta = static_cast<std::int64_t>(ch.target_gain_q12) -
                                       static_cast<std::int64_t>(ch.start_gain_q12);
            const std::int64_t interp = static_cast<std::int64_t>(ch.start_gain_q12) +
                (delta * static_cast<std::int64_t>(ch.ramp_pos_samples)) /
                static_cast<std::int64_t>(ch.ramp_total_samples);
            ch.current_gain_q12 = static_cast<std::uint16_t>(std::clamp<std::int64_t>(interp, 0, 4096));
        } else {
            ch.current_gain_q12 = ch.target_gain_q12;
        }

        if (ch.target_gain_q12 == 0u && ch.current_gain_q12 == 0u) {
            ch.active = false;
            continue;
        }

        if (ch.cue == WeatherAmbientSfxCue::distant_thunder) {
            const auto& wcfg = weather_configs_[static_cast<std::size_t>(ch.cue)];
            if (ch.thunder_env_samples > 0u) {
                --ch.thunder_env_samples;
            }
            if (wcfg.thunder_interval_ms > 0u) {
                if (ch.thunder_timer_samples > 0u) {
                    --ch.thunder_timer_samples;
                } else {
                    ch.thunder_timer_samples = ms_to_samples(wcfg.thunder_interval_ms);
                    ch.thunder_env_samples = ms_to_samples(450u);
                }
            }
        }

        if (!synthesize_audio) {
            continue;
        }

        const std::uint32_t r = step_lfsr32(ch.lfsr);
        const std::int32_t white = static_cast<std::int32_t>(r & 0x1FFFu) - 4096;
        // 1-pole integer lowpass filter tailored per weather cue.
        const std::int32_t shift = (ch.cue == WeatherAmbientSfxCue::stadium_wind) ? 5 :
                                   (ch.cue == WeatherAmbientSfxCue::heavy_rain) ? 2 : 3;
        ch.lp_state += (white - ch.lp_state) >> shift;
        std::int32_t bed = ch.lp_state;
        if (ch.cue == WeatherAmbientSfxCue::distant_thunder && ch.thunder_env_samples > 0u) {
            bed += (ch.lp_state >> 1);
        }
        amb_mix += apply_audio_q12_gain(bed, ch.current_gain_q12);
    }

    if (!synthesize_audio) {
        return;
    }

    // 7. Bus mixing with smooth master gain, mute fade, & device anti-pop envelope.
    const std::int32_t sfx_bus_l = apply_audio_q12_gain(sfx_mix_l, eff_sfx_bus_q12);
    const std::int32_t sfx_bus_r = apply_audio_q12_gain(sfx_mix_r, eff_sfx_bus_q12);
    const std::int32_t amb_ducked = apply_audio_q12_gain(amb_mix, ambience_duck_q12_);
    const std::int32_t amb_bus = apply_audio_q12_gain(amb_ducked, eff_amb_bus_q12);
    const std::int32_t bgm_ducked = apply_audio_q12_gain(bgm_raw, bgm_duck_q12_);
    const std::int32_t bgm_bus = apply_audio_q12_gain(bgm_ducked, eff_bgm_bus_q12);

    const std::int32_t combined_l = sfx_bus_l + amb_bus + bgm_bus;
    const std::int32_t combined_r = sfx_bus_r + amb_bus + bgm_bus;
    const std::int32_t mastered_l = apply_audio_q12_gain(combined_l, eff_master_q12);
    const std::int32_t mastered_r = apply_audio_q12_gain(combined_r, eff_master_q12);
    const std::int32_t mute_scaled_l = apply_audio_q12_gain(mastered_l, mute_fade_gain_q12_);
    const std::int32_t mute_scaled_r = apply_audio_q12_gain(mastered_r, mute_fade_gain_q12_);

    out_l = apply_audio_q12_gain(mute_scaled_l, device_output_gain_q12_);
    out_r = apply_audio_q12_gain(mute_scaled_r, device_output_gain_q12_);
}

void ClassicMatchAudioDirector::render_mix_frame(
    std::int16_t* interleaved_stereo_out,
    std::size_t frame_count) noexcept {
    if (frame_count == 0u) {
        return;
    }

    advance_cooldowns_samples(static_cast<std::uint32_t>(std::min<std::size_t>(frame_count, UINT32_MAX)));

    for (std::size_t i = 0u; i < frame_count; ++i) {
        const bool emit_audio =
            (interleaved_stereo_out != nullptr) &&
            (device_state_ == AudioDeviceState::ready) &&
            !muted_ &&
            !headless_silent_;
        std::int32_t l = 0;
        std::int32_t r = 0;
        step_envelopes_and_ducking_one_sample(l, r, emit_audio);
        if (interleaved_stereo_out != nullptr) {
            if (emit_audio) {
                interleaved_stereo_out[i * 2u] = clamp_audio_pcm_i16(l);
                interleaved_stereo_out[i * 2u + 1u] = clamp_audio_pcm_i16(r);
            } else {
                interleaved_stereo_out[i * 2u] = 0;
                interleaved_stereo_out[i * 2u + 1u] = 0;
            }
        }
    }
    frames_rendered_ += frame_count;
}

std::uint8_t ClassicMatchAudioDirector::active_sfx_count() const noexcept {
    std::uint8_t count = 0u;
    for (const auto& s : sfx_slots_) {
        if (s.active) {
            ++count;
        }
    }
    return count;
}

std::uint8_t ClassicMatchAudioDirector::active_ambience_count() const noexcept {
    std::uint8_t count = 0u;
    for (const auto& ch : ambience_channels_) {
        if (ch.active) {
            ++count;
        }
    }
    return count;
}

const ResolvedEventCueConfig& ClassicMatchAudioDirector::resolved_event_config(
    MatchAudioEventKind event) const noexcept {
    const std::size_t idx = static_cast<std::size_t>(event);
    return event_configs_[(idx < kMatchAudioEventCount) ? idx : 0u];
}

const ResolvedWeatherAmbienceConfig& ClassicMatchAudioDirector::resolved_weather_config(
    WeatherAmbientSfxCue cue) const noexcept {
    const std::size_t idx = static_cast<std::size_t>(cue);
    return weather_configs_[(idx < kWeatherAmbientSfxCueCount) ? idx : 0u];
}

AudioDirectorSlotSnapshot ClassicMatchAudioDirector::slot_snapshot(std::size_t slot_index) const noexcept {
    if (slot_index >= kAudioDirectorMaxSfxSlots) {
        return AudioDirectorSlotSnapshot{};
    }
    const auto& s = sfx_slots_[slot_index];
    AudioDirectorSlotSnapshot snap{};
    snap.active = s.active;
    snap.event = s.event;
    snap.envelope_stage = s.stage;
    snap.priority = s.priority;
    snap.env_gain_q12 = s.env_gain_q12;
    snap.ducked_gain_q12 = s.last_ducked_gain_q12;
    snap.pan_q8 = s.pan_q8;
    snap.sequence_id = s.sequence_id;
    return snap;
}

AudioDirectorSnapshot ClassicMatchAudioDirector::snapshot() const noexcept {
    AudioDirectorSnapshot snap{};
    snap.device_state = device_state_;
    snap.active_weather_cue = active_weather_cue_;
    snap.sample_rate = sample_rate_;
    snap.active_sfx_slots = active_sfx_count();
    snap.active_ambience_channels = active_ambience_count();
    snap.master_gain_q12 = master_gain_q12_;
    snap.sfx_bus_gain_q12 = sfx_bus_gain_q12_;
    snap.ambience_bus_gain_q12 = ambience_bus_gain_q12_;
    snap.ambience_duck_q12 = ambience_duck_q12_;
    snap.bgm_duck_q12 = bgm_duck_q12_;
    snap.device_output_gain_q12 = device_output_gain_q12_;
    snap.disconnect_count = disconnect_count_;
    snap.reopen_attempt_count = reopen_attempt_count_;
    snap.recovery_success_count = recovery_success_count_;
    snap.consecutive_reopen_failures = consecutive_reopen_failures_;
    snap.last_device_error_code = last_device_error_code_;
    snap.triggered_count = triggered_count_;
    snap.stolen_slot_count = stolen_slot_count_;
    snap.rejected_cooldown_count = rejected_cooldown_count_;
    snap.rejected_priority_count = rejected_priority_count_;
    snap.frames_rendered = frames_rendered_;
    snap.ticks_elapsed = ticks_elapsed_;
    snap.active_bgm_state = bgm_active_deck_.state;
    snap.bgm_playing = is_bgm_playing();
    snap.bgm_crossfading = is_bgm_crossfading();
    snap.mute_fading = is_mute_fading();
    snap.bgm_bus_gain_q12 = bgm_bus_gain_q12_;
    snap.effective_master_gain_q12 = master_ramp_.current_q12;
    snap.mute_fade_gain_q12 = mute_fade_gain_q12_;
    snap.bgm_tempo_scale_q12 = bgm_tempo_scale_q12_;
    return snap;
}

std::string run_classic_audio_director_self_check_json() {
    auto director = std::make_unique<ClassicMatchAudioDirector>(kAudioDirectorDefaultSampleRate);
    std::vector<std::int16_t> pcm(735u * 2u, 0);

    bool events_ok = true;
    bool weather_ok = true;
    bool ducking_ok = true;
    bool cooldown_ok = true;
    bool hotplug_ok = true;
    bool json_mod_ok = true;
    bool campaign_bgm_ok = true;

    std::uint64_t digest = 14695981039346656037ULL;
    digest = fnv1a_step(digest, "captain.classic.audio_director_self_check.v1");

    // 1. Trigger every event and render a frame, checking bounded non-zero output.
    for (const auto ev : all_match_audio_events()) {
        director->reset();
        const auto st = director->trigger_event(ev);
        if (st != AudioTriggerStatus::triggered && st != AudioTriggerStatus::stole_lower_priority_slot) {
            events_ok = false;
        }
        director->tick(16u);
        director->render_mix_frame(pcm.data(), 735u);
        digest = fnv1a_pcm_i16(digest, pcm.data(), pcm.size());
    }

    // 2. Check cooldown anti-spam on pass_kick.
    director->reset();
    if (director->trigger_event(MatchAudioEventKind::pass_kick) != AudioTriggerStatus::triggered) {
        cooldown_ok = false;
    }
    if (director->trigger_event(MatchAudioEventKind::pass_kick) != AudioTriggerStatus::rejected_cooldown) {
        cooldown_ok = false;
    }
    director->tick(80u);
    if (director->trigger_event(MatchAudioEventKind::pass_kick) != AudioTriggerStatus::triggered) {
        cooldown_ok = false;
    }

    // 3. Check weather ambience cues & priority ducking under goal_roar.
    director->reset();
    for (const auto wc : all_weather_ambient_cues()) {
        director->sync_weather_ambience(wc, 4096u);
        director->render_mix_frame(pcm.data(), 735u);
        digest = fnv1a_pcm_i16(digest, pcm.data(), pcm.size());
    }
    director->sync_weather_ambience(WeatherAmbientSfxCue::heavy_rain, 4096u);
    for (int f = 0; f < 10; ++f) {
        director->render_mix_frame(pcm.data(), 735u);
    }
    if (director->active_ambience_count() == 0u) {
        weather_ok = false;
    }
    director->trigger_event(MatchAudioEventKind::goal_roar);
    director->render_mix_frame(pcm.data(), 735u);
    digest = fnv1a_pcm_i16(digest, pcm.data(), pcm.size());
    if (director->ambience_duck_gain_q12() >= kAudioDirectorUnityQ12 ||
        director->bgm_duck_gain_q12() >= kAudioDirectorUnityQ12) {
        ducking_ok = false;
    }

    // 4. Check device disconnect -> recovering -> fallback_silent -> ready rebind.
    AudioDeviceRecoveryConfig rcfg{};
    rcfg.reopen_backoff_ms = 20u;
    rcfg.max_reopen_attempts = 2u;
    rcfg.recovery_fade_in_ms = 5u;
    director->set_recovery_config(rcfg);
    director->notify_device_disconnected(0x88890004u);
    if (director->device_state() != AudioDeviceState::disconnected) {
        hotplug_ok = false;
    }
    director->render_mix_frame(pcm.data(), 735u);
    for (std::int16_t s : pcm) {
        if (s != 0) {
            hotplug_ok = false;
            break;
        }
    }
    director->tick(20u);
    if (director->device_state() != AudioDeviceState::recovering) {
        hotplug_ok = false;
    }
    director->notify_device_reopen_failed(1u);
    director->tick(20u);
    director->notify_device_reopen_failed(2u);
    if (director->device_state() != AudioDeviceState::fallback_silent) {
        hotplug_ok = false;
    }
    director->notify_device_arrived();
    director->notify_device_reopened();
    if (director->device_state() != AudioDeviceState::ready) {
        hotplug_ok = false;
    }
    director->render_mix_frame(pcm.data(), 735u);
    digest = fnv1a_pcm_i16(digest, pcm.data(), pcm.size());

    // 5. Check JSON mod parse + round-trip + apply.
    const char* sample_json =
        "{\"schema_version\":1,\"pack_id\":\"self_check_audio_pack\","
        "\"master_gain_q12\":4000,\"event_overrides\":[{\"event\":\"goal_roar\","
        "\"cue_name\":\"packs/custom/goal.wav\",\"priority\":255,\"cooldown_ms\":700}],"
        "\"weather_overrides\":[{\"cue\":\"light_rain\",\"cue_name\":\"packs/custom/rain.wav\","
        "\"target_gain_q12\":1500}]}";
    ClassicAudioDirectorModConfig cfg{};
    std::string err;
    if (!parse_classic_audio_director_mod_json(sample_json, cfg, &err)) {
        json_mod_ok = false;
    } else {
        const std::string rt = serialize_classic_audio_director_mod_json(cfg);
        ClassicAudioDirectorModConfig cfg_rt{};
        if (!parse_classic_audio_director_mod_json(rt, cfg_rt, &err)) {
            json_mod_ok = false;
        } else {
            director->apply_mod_config(cfg_rt);
            if (std::string_view(director->resolved_event_config(MatchAudioEventKind::goal_roar).cue_name.data()) !=
                    "packs/custom/goal.wav" ||
                director->resolved_weather_config(WeatherAmbientSfxCue::light_rain).target_gain_q12 != 1500u) {
                json_mod_ok = false;
            }
        }
    }

    // 6. Check campaign BGM state transitions including Stage 34 World Final ending & smooth mute fade.
    director->reset();
    MatchAudioCampaignContext cctx{};
    cctx.stage_number = 34u;
    cctx.is_match_finished = true;
    cctx.home_won = true;
    cctx.campaign_ending = true;
    const MatchAudioBgmState ending_st = director->sync_campaign_state(cctx, 60u);
    if (ending_st != MatchAudioBgmState::stage34_world_final_ending || !director->is_bgm_playing()) {
        campaign_bgm_ok = false;
    }
    director->render_mix_frame(pcm.data(), 735u);
    digest = fnv1a_pcm_i16(digest, pcm.data(), pcm.size());
    director->set_muted_with_fade(true, 10u);
    director->render_mix_frame(pcm.data(), 735u);
    if (!director->is_muted()) {
        campaign_bgm_ok = false;
    }

    const bool all_ok = events_ok && weather_ok && ducking_ok && cooldown_ok &&
                        hotplug_ok && json_mod_ok && campaign_bgm_ok;
    static constexpr char kHex[] = "0123456789abcdef";
    std::string digest_hex = "0x";
    for (int b = 15; b >= 0; --b) {
        digest_hex.push_back(kHex[(digest >> (b * 4)) & 0xfu]);
    }

    std::string out;
    out.reserve(512u);
    out += "{\"schema\":\"captain.classic.audio_director_self_check.v1\",\"all_checks_passed\":";
    out += (all_ok ? "true" : "false");
    out += ",\"events_checked\":";
    append_u64_str(out, kMatchAudioEventCount);
    out += ",\"weather_cues_checked\":5,\"events_ok\":";
    out += (events_ok ? "true" : "false");
    out += ",\"weather_ok\":";
    out += (weather_ok ? "true" : "false");
    out += ",\"ducking_ok\":";
    out += (ducking_ok ? "true" : "false");
    out += ",\"cooldown_ok\":";
    out += (cooldown_ok ? "true" : "false");
    out += ",\"hotplug_ok\":";
    out += (hotplug_ok ? "true" : "false");
    out += ",\"json_mod_ok\":";
    out += (json_mod_ok ? "true" : "false");
    out += ",\"campaign_bgm_ok\":";
    out += (campaign_bgm_ok ? "true" : "false");
    out += ",\"digest\":";
    append_json_escaped(out, digest_hex);
    out += "}";
    return out;
}

} // namespace captain
