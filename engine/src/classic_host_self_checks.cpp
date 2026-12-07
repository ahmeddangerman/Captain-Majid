#include "classic_host_offline_extras.hpp"

#include "captain/classic_agy_achievements.hpp"
#include "captain/classic_agy_tutorial.hpp"
#include "captain/classic_match_audio_director.hpp"
#include "captain/classic_match_weather_cycle.hpp"
#include "captain/classic_pc_first_run_config.hpp"
#include "captain/classic_sp_campaign_flow.hpp"
#include "captain/classic_sp_menu_polish.hpp"
#include "captain/classic_sprite_animation_timeline.hpp"
#include "captain/presentation_ecs.hpp"

namespace captain {
namespace detail {

void append_chiptune_phrase(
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
constexpr std::uint8_t R_ = kChiptuneRest;
constexpr std::uint8_t T_ = kChiptuneTie;
constexpr std::uint8_t C2 = 36u, Cs2 = 37u, D2 = 38u, Ds2 = 39u, E2 = 40u, F2 = 41u;
constexpr std::uint8_t Fs2 = 42u, G2 = 43u, Gs2 = 44u, A2 = 45u, As2 = 46u, B2 = 47u;
constexpr std::uint8_t C3 = 48u, Cs3 = 49u, D3 = 50u, Ds3 = 51u, E3 = 52u, F3 = 53u;
constexpr std::uint8_t Fs3 = 54u, G3 = 55u, Gs3 = 56u, A3 = 57u, As3 = 58u, B3 = 59u;
constexpr std::uint8_t C4 = 60u, Cs4 = 61u, D4 = 62u, Ds4 = 63u, E4 = 64u, F4 = 65u;
constexpr std::uint8_t Fs4 = 66u, G4 = 67u, Gs4 = 68u, A4 = 69u, As4 = 70u, B4 = 71u;
constexpr std::uint8_t C5 = 72u, Cs5 = 73u, D5 = 74u, Ds5 = 75u, E5 = 76u, F5 = 77u;
constexpr std::uint8_t Fs5 = 78u, G5 = 79u, Gs5 = 80u, A5 = 81u, As5 = 82u, B5 = 83u;
constexpr std::uint8_t C6 = 84u;
} // namespace cnotes

ChiptuneBgmSequence build_chiptune_bgm_sequence(ClassicChiptuneBgmTrack track) {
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


std::vector<ChiptuneSfxFrame> build_chiptune_sfx_frames(ClassicChiptuneSfx sfx) {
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


std::uint64_t chiptune_self_check_fold(std::uint64_t acc, std::uint64_t digest) noexcept {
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

ChiptuneSelfCheckPcmStats chiptune_self_check_stats(const std::vector<std::int16_t>& pcm) noexcept {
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

ClassicHostAudioFrameInput chiptune_self_check_input(
    ClassicHostMatchFlowState flow_state,
    std::uint8_t stage_number) noexcept {
    ClassicHostAudioFrameInput in{};
    in.stage_number = stage_number;
    in.period = (flow_state == ClassicHostMatchFlowState::penalty_shootout) ? std::uint8_t{5u} : std::uint8_t{1u};
    in.clock_seconds_remaining = 180u;
    in.flow_state = flow_state;
    return in;
}

void run_classic_chiptune_self_check_pass(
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
ClassicChiptuneSelfCheckReport run_classic_chiptune_self_check(std::size_t frames_per_scenario) {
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

std::string format_classic_chiptune_self_check_json(const ClassicChiptuneSelfCheckReport& rep) {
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


// ===========================================================================
// Host offline-extras self-checks & contextual legend definitions
// ===========================================================================

ClassicCampaignStageMeta classic_campaign_stage_meta(std::uint8_t stage0) {
    if (stage0 >= 34u) {
        throw std::invalid_argument("Classic campaign stage must be in 0..33");
    }
    struct RivalRow {
        const char* en;
        const char* ar;
        const char* ja;
    };
    static constexpr RivalRow kRivals[34] = {
        {"Fluminense", "\xD9\x81\xD9\x84\xD9\x88\xD9\x85\xD9\x8A\xD9\x86\xD9\x8A\xD9\x86\xD8\xB3\xD9\x8A", "\xE3\x83\x95\xE3\x83\xAB\xE3\x83\x9F\xE3\x83\x8D\xE3\x83\xB3\xE3\x82\xBB"},
        {"Corinthians", "\xD9\x83\xD9\x88\xD8\xB1\xD9\x8A\xD9\x86\xD8\xAB\xD9\x8A\xD8\xA7\xD9\x86\xD8\xB2", "\xE3\x82\xB3\xE3\x83\xAA\xE3\x83\xB3\xE3\x83\x81\xE3\x83\xA3\xE3\x83\xB3\xE3\x82\xB9"},
        {"Gremio", "\xD8\xBA\xD8\xB1\xD9\x8A\xD9\x85\xD9\x8A\xD9\x88", "\xE3\x82\xB0\xE3\x83\xAC\xE3\x83\x9F\xE3\x82\xAA"},
        {"Palmeiras", "\xD8\xA8\xD8\xA7\xD9\x84\xD9\x85\xD9\x8A\xD8\xB1\xD8\xA7\xD8\xB3", "\xE3\x83\x91\xE3\x83\xAB\xE3\x83\xA1\xE3\x82\xA4\xE3\x83\xA9\xE3\x82\xB9"},
        {"Santos", "\xD8\xB3\xD8\xA7\xD9\x86\xD8\xAA\xD9\x88\xD8\xB3", "\xE3\x82\xB5\xE3\x83\xB3\xE3\x83\x88\xE3\x82\xB9"},
        {"Flamengo", "\xD9\x81\xD9\x84\xD8\xA7\xD9\x85\xD9\x8A\xD9\x86\xD8\xBA\xD9\x88", "\xE3\x83\x95\xE3\x83\xA9\xE3\x83\xA1\xE3\x83\xB3\xE3\x82\xB4"},
        {"Kunimi High", "\xD8\xAB\xD8\xA7\xD9\x86\xD9\x88\xD9\x8A\xD8\xA9 \xD9\x83\xD9\x88\xD9\x86\xD9\x8A\xD9\x85\xD9\x8A", "\xE5\x9B\xBD\xE8\xA6\x8B\xE5\xAD\xA6\xE9\x99\xA2"},
        {"Akita Shoko", "\xD8\xA3\xD9\x83\xD9\x8A\xD8\xAA\xD8\xA7 \xD8\xB4\xD9\x88\xD9\x83\xD9\x88", "\xE7\xA7\x8B\xE7\x94\xB0\xE5\x95\x86\xE5\xB7\xA5"},
        {"Tatsunami High", "\xD8\xAA\xD8\xA7\xD8\xAA\xD8\xB3\xD9\x88\xD9\x86\xD8\xA7\xD9\x85\xD9\x8A", "\xE7\xAB\x8B\xE6\xB5\xAA\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Musashi High", "\xD9\x85\xD9\x88\xD8\xB3\xD8\xA7\xD8\xB4\xD9\x8A", "\xE6\xAD\xA6\xE8\x94\xB5\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Furano High", "\xD9\x81\xD9\x88\xD8\xB1\xD8\xA7\xD9\x86\xD9\x88", "\xE3\x81\xB5\xE3\x82\x89\xE3\x81\xAE\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Toho Academy", "\xD8\xA3\xD9\x83\xD8\xA7\xD8\xAF\xD9\x8A\xD9\x85\xD9\x8A\xD8\xA9 \xD8\xAA\xD9\x88\xD9\x87\xD9\x88", "\xE6\x9D\xB1\xE9\x82\xA6\xE5\xAD\xA6\xE5\x9C\x92"},
        {"Azumaichi High", "\xD8\xA3\xD8\xB2\xD9\x88\xD9\x85\xD8\xA7\xD8\xA5\xD9\x8A\xD8\xAA\xD8\xB4\xD9\x8A", "\xE6\x9D\xB1\xE4\xB8\x80\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Vasco Youth", "\xD9\x81\xD8\xA7\xD8\xB3\xD9\x83\xD9\x88 \xD9\x84\xD9\x84\xD8\xB4\xD8\xA8\xD8\xA7\xD8\xA8", "\xE3\x83\x90\xE3\x82\xB9\xE3\x82\xB3\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Roma Youth", "\xD8\xB1\xD9\x88\xD9\x85\xD8\xA7 \xD9\x84\xD9\x84\xD8\xB4\xD8\xA8\xD8\xA7\xD8\xA8", "\xE3\x83\xAD\xE3\x83\xBC\xE3\x83\x9E\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Uruguay Warmup", "\xD8\xA3\xD9\x88\xD8\xB1\xD9\x88\xD8\xBA\xD9\x88\xD8\xA7\xD9\x8A \xD8\xA7\xD9\x84\xD9\x88\xD8\xAF\xD9\x8A", "\xE3\x82\xA6\xE3\x83\xAB\xE3\x82\xB0\xE3\x82\xA2\xE3\x82\xA4\xE8\xA6\xAA\xE5\x96\x84"},
        {"Hamburg SV", "\xD9\x87\xD8\xA7\xD9\x85\xD8\xA8\xD9\x88\xD8\xB1\xD8\xBA", "\xE3\x83\x8F\xE3\x83\xB3\xE3\x83\x96\xE3\x83\xAB\xE3\x82\xB0SV"},
        {"Japan Red Select", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD9\x8A\xD8\xA7\xD8\xA8\xD8\xA7\xD9\x86 \xD8\xA7\xD9\x84\xD8\xB1\xD8\xAF\xD9\x8A\xD9\x81", "\xE5\x85\xA8\xE6\x97\xA5\xE6\x9C\xAC\xE9\x81\xB8\xE6\x8A\x9C"},
        {"Nankatsu High", "\xD9\x85\xD8\xAF\xD8\xB1\xD8\xB3\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xAC\xD8\xAF", "\xE5\x8D\x97\xE8\x91\x9B\xE9\xAB\x98\xE6\xA0\xA1"},
        {"Syria Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xB3\xD9\x88\xD8\xB1\xD9\x8A\xD8\xA7", "\xE3\x82\xB7\xE3\x83\xAA\xE3\x82\xA2\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"China Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xB5\xD9\x8A\xD9\x86", "\xE4\xB8\xAD\xE5\x9B\xBD\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Iran Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA5\xD9\x8A\xD8\xB1\xD8\xA7\xD9\x86", "\xE3\x82\xA4\xE3\x83\xA9\xE3\x83\xB3\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"North Korea Youth", "\xD9\x83\xD9\x88\xD8\xB1\xD9\x8A\xD8\xA7 \xD8\xA7\xD9\x84\xD8\xB4\xD9\x85\xD8\xA7\xD9\x84\xD9\x8A\xD8\xA9", "\xE6\x9C\x9D\xE9\xAE\xAE\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Saudi Arabia Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xB3\xD8\xB9\xD9\x88\xD8\xAF\xD9\x8A\xD8\xA9", "\xE3\x82\xB5\xE3\x82\xA6\xE3\x82\xB8\xE3\x82\xA2\xE3\x83\xA9\xE3\x83\x93\xE3\x82\xA2"},
        {"South Korea Youth", "\xD9\x83\xD9\x88\xD8\xB1\xD9\x8A\xD8\xA7 \xD8\xA7\xD9\x84\xD8\xAC\xD9\x86\xD9\x88\xD8\xA8\xD9\x8A\xD8\xA9", "\xE9\x9F\x93\xE5\x9B\xBD\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Poland Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA8\xD9\x88\xD9\x84\xD9\x86\xD8\xAF\xD8\xA7", "\xE3\x83\x9D\xE3\x83\xBC\xE3\x83\xA9\xE3\x83\xB3\xE3\x83\x89\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"England Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA5\xD9\x86\xD8\xAC\xD9\x84\xD8\xAA\xD8\xB1\xD8\xA7", "\xE3\x82\xA4\xE3\x83\xB3\xE3\x82\xB0\xE3\x83\xA9\xE3\x83\xB3\xE3\x83\x89\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Soviet Youth", "\xD8\xA7\xD9\x84\xD8\xA7\xD8\xAA\xD8\xAD\xD8\xA7\xD8\xAF \xD8\xA7\xD9\x84\xD8\xB3\xD9\x88\xD9\x81\xD9\x8A\xD8\xAA\xD9\x8A", "\xE3\x82\xBD\xE3\x83\x93\xE3\x82\xA8\xE3\x83\x88\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"France Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD9\x81\xD8\xB1\xD9\x86\xD8\xB3\xD8\xA7", "\xE3\x83\x95\xE3\x83\xA9\xE3\x83\xB3\xE3\x82\xB9\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Netherlands Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD9\x87\xD9\x88\xD9\x84\xD9\x86\xD8\xAF\xD8\xA7", "\xE3\x82\xAA\xE3\x83\xA9\xE3\x83\xB3\xE3\x83\x80\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Argentina Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xAC\xD9\x86\xD8\xAA\xD9\x8A\xD9\x86", "\xE3\x82\xA2\xE3\x83\xAB\xE3\x82\xBC\xE3\x83\xB3\xE3\x83\x81\xE3\x83\xB3\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Italy Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA5\xD9\x8A\xD8\xB7\xD8\xA7\xD9\x84\xD9\x8A\xD8\xA7", "\xE3\x82\xA4\xE3\x82\xBF\xE3\x83\xAA\xE3\x82\xA2\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"West Germany Youth", "\xD8\xA3\xD9\x84\xD9\x85\xD8\xA7\xD9\x86\xD9\x8A\xD8\xA7 \xD8\xA7\xD9\x84\xD8\xBA\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9", "\xE8\xA5\xBF\xE3\x83\x89\xE3\x82\xA4\xE3\x83\x84\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"},
        {"Brazil Youth", "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xA8\xD8\xB1\xD8\xA7\xD8\xB2\xD9\x8A\xD9\x84", "\xE3\x83\x96\xE3\x83\xA9\xE3\x82\xB8\xE3\x83\xAB\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9"}
    };

    ClassicCampaignStageMeta out{};
    out.stage_zero_based = stage0;
    out.stage_one_based = static_cast<std::uint8_t>(stage0 + 1u);
    out.campaign_act = default_classic_campaign_for_stage(stage0);
    out.cup_index = classic_campaign_cup_index(stage0);
    out.opponent_team_id = static_cast<std::uint8_t>(stage0 + 3u);
    out.home_captain_player_type = 1u;
    out.home_keeper_player_type = (stage0 <= 5u) ? std::uint8_t{11u} : std::uint8_t{4u};
    out.home_keeper_slot = 0u;
    out.away_keeper_slot = 11u;
    out.captain_slot = 10u;
    out.halftime_commentary_id = classic_halftime_commentary_id(stage0);

    if (stage0 <= 5u) {
        out.home_team_en = "Sao Paulo";
        out.home_team_ar = "\xD8\xB3\xD8\xA7\xD9\x88 \xD8\xA8\xD8\xA7\xD9\x88\xD9\x84\xD9\x88";
        out.home_team_ja = "\xE3\x82\xB5\xE3\x83\xB3\xE3\x83\x91\xE3\x82\xA6\xE3\x83\xAD";
    } else if (stage0 <= 12u) {
        out.home_team_en = "Nankatsu High";
        out.home_team_ar = "\xD9\x85\xD8\xAF\xD8\xB1\xD8\xB3\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xAC\xD8\xAF";
        out.home_team_ja = "\xE5\x8D\x97\xE8\x91\x9B\xE9\xAB\x98\xE6\xA0\xA1";
    } else {
        out.home_team_en = "Japan Youth";
        out.home_team_ar = "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD9\x8A\xD8\xA7\xD8\xA8\xD8\xA7\xD9\x86";
        out.home_team_ja = "\xE5\x85\xA8\xE6\x97\xA5\xE6\x9C\xAC\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9";
    }
    const auto& r = kRivals[stage0];
    out.opponent_team_en = r.en;
    out.opponent_team_ar = r.ar;
    out.opponent_team_ja = r.ja;
    return out;
}

std::uint64_t classic_campaign_fnv_step(std::uint64_t h, const char* cstr) noexcept {
    if (cstr) {
        for (const char* p = cstr; *p != '\0'; ++p) {
            h ^= static_cast<std::uint64_t>(static_cast<unsigned char>(*p));
            h *= 1099511628211ULL;
        }
    }
    h ^= 0xffULL;
    h *= 1099511628211ULL;
    return h;
}

std::uint64_t classic_campaign_fnv_u64(std::uint64_t h, std::uint64_t v) noexcept {
    for (int b = 0; b < 8; ++b) {
        h ^= static_cast<std::uint64_t>((v >> (b * 8)) & 0xffULL);
        h *= 1099511628211ULL;
    }
    return h;
}

ClassicCampaignSelfCheckReport run_classic_campaign_self_check(
    const MatchContent& content,
    const ClassicNameBankOverride* custom_names) {
    ClassicCampaignSelfCheckReport report{};
    report.stage_count = 34u;
    report.fixture_provider_loaded =
        content.data.has_value() && has_classic_fixture_selection_providers(*content.data);

    std::uint64_t h = 14695981039346656037ULL;
    h = classic_campaign_fnv_step(h, "captain.classic.campaign_self_check.v1");
    h = classic_campaign_fnv_u64(h, report.fixture_provider_loaded ? 1ULL : 0ULL);

    for (std::uint8_t s0 = 0u; s0 < 34u; ++s0) {
        const auto meta = classic_campaign_stage_meta(s0);
        const auto story_sum = classic_stage_story_summary(s0);

        const bool act_ok =
            !classic_campaign_act_label(meta.campaign_act, ClassicLanguage::english).empty() &&
            !classic_campaign_act_label(meta.campaign_act, ClassicLanguage::arabic).empty() &&
            !classic_campaign_act_label(meta.campaign_act, ClassicLanguage::japanese).empty();
        const bool cup_ok =
            !classic_campaign_cup_label(meta.cup_index, ClassicLanguage::english).empty() &&
            !classic_campaign_cup_label(meta.cup_index, ClassicLanguage::arabic).empty() &&
            !classic_campaign_cup_label(meta.cup_index, ClassicLanguage::japanese).empty();
        const bool captain_ok =
            !classic_player_type_name(meta.home_captain_player_type, ClassicLanguage::english, custom_names).empty() &&
            !classic_player_type_name(meta.home_captain_player_type, ClassicLanguage::arabic, custom_names).empty() &&
            !classic_player_type_name(meta.home_captain_player_type, ClassicLanguage::japanese, custom_names).empty();
        const bool keeper_ok =
            !classic_player_type_name(meta.home_keeper_player_type, ClassicLanguage::english, custom_names).empty() &&
            !classic_player_type_name(meta.home_keeper_player_type, ClassicLanguage::arabic, custom_names).empty() &&
            !classic_player_type_name(meta.home_keeper_player_type, ClassicLanguage::japanese, custom_names).empty();

        const bool en_ok = meta.home_team_en[0] != '\0' && meta.opponent_team_en[0] != '\0' && act_ok && cup_ok && captain_ok && keeper_ok;
        const bool ar_ok = meta.home_team_ar[0] != '\0' && meta.opponent_team_ar[0] != '\0' && act_ok && cup_ok && captain_ok && keeper_ok;
        const bool ja_ok = meta.home_team_ja[0] != '\0' && meta.opponent_team_ja[0] != '\0' && act_ok && cup_ok && captain_ok && keeper_ok;
        if (en_ok) ++report.localized_en_count;
        if (ar_ok) ++report.localized_ar_count;
        if (ja_ok) ++report.localized_ja_count;

        bool fixture_ok = true;
        if (report.fixture_provider_loaded) {
            try {
                (void)select_classic_fixture_content(*content.data, s0);
                ++report.fixture_selected_stage_count;
            } catch (const std::exception&) {
                fixture_ok = false;
            }
        }
        if (en_ok && ar_ok && ja_ok && fixture_ok && !story_sum.default_scene_id.empty()) {
            ++report.covered_stage_count;
        }

        h = classic_campaign_fnv_u64(h, meta.stage_one_based);
        h = classic_campaign_fnv_u64(h, meta.campaign_act);
        h = classic_campaign_fnv_u64(h, meta.cup_index);
        h = classic_campaign_fnv_u64(h, meta.opponent_team_id);
        h = classic_campaign_fnv_u64(h, meta.home_captain_player_type);
        h = classic_campaign_fnv_u64(h, meta.home_keeper_player_type);
        h = classic_campaign_fnv_u64(h, meta.home_keeper_slot);
        h = classic_campaign_fnv_u64(h, meta.away_keeper_slot);
        h = classic_campaign_fnv_u64(h, meta.halftime_commentary_id);
        h = classic_campaign_fnv_step(h, meta.home_team_en);
        h = classic_campaign_fnv_step(h, meta.home_team_ar);
        h = classic_campaign_fnv_step(h, meta.home_team_ja);
        h = classic_campaign_fnv_step(h, meta.opponent_team_en);
        h = classic_campaign_fnv_step(h, meta.opponent_team_ar);
        h = classic_campaign_fnv_step(h, meta.opponent_team_ja);
        h = classic_campaign_fnv_step(h, story_sum.default_scene_id.data());
        report.stages[s0] = meta;
    }

    report.campaign_digest = h;
    report.all_checks_passed =
        report.covered_stage_count == report.stage_count &&
        report.localized_en_count == report.stage_count &&
        report.localized_ar_count == report.stage_count &&
        report.localized_ja_count == report.stage_count &&
        (!report.fixture_provider_loaded || report.fixture_selected_stage_count == report.stage_count);
    return report;
}

void classic_campaign_append_json_escaped(std::string& out, const char* cstr) {
    if (!cstr) {
        return;
    }
    static constexpr char kHex[] = "0123456789abcdef";
    for (const char* p = cstr; *p != '\0'; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20u) {
                out += "\\u00";
                out.push_back(kHex[(c >> 4) & 0xfu]);
                out.push_back(kHex[c & 0xfu]);
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
}

std::string format_classic_campaign_self_check_json(const ClassicCampaignSelfCheckReport& report) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(8192u);
    out += "{\"schema\":\"captain.classic.campaign_self_check.v1\",\"all_checks_passed\":";
    out += (report.all_checks_passed ? "true" : "false");
    out += ",\"stage_count\":" + std::to_string(report.stage_count);
    out += ",\"covered_stage_count\":" + std::to_string(report.covered_stage_count);
    out += ",\"localized_en_count\":" + std::to_string(report.localized_en_count);
    out += ",\"localized_ar_count\":" + std::to_string(report.localized_ar_count);
    out += ",\"localized_ja_count\":" + std::to_string(report.localized_ja_count);
    out += ",\"fixture_provider_loaded\":";
    out += (report.fixture_provider_loaded ? "true" : "false");
    out += ",\"fixture_selected_stage_count\":" + std::to_string(report.fixture_selected_stage_count);
    out += ",\"campaign_digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.push_back(kHex[(report.campaign_digest >> (b * 4)) & 0xfu]);
    }
    out += "\",\"stages\":[";
    for (std::size_t i = 0u; i < 34u; ++i) {
        const auto& s = report.stages[i];
        if (i > 0u) {
            out.push_back(',');
        }
        out += "{\"stage\":" + std::to_string(static_cast<unsigned>(s.stage_one_based));
        out += ",\"act\":" + std::to_string(static_cast<unsigned>(s.campaign_act));
        out += ",\"cup\":" + std::to_string(static_cast<unsigned>(s.cup_index));
        out += ",\"opponent_team_id\":" + std::to_string(static_cast<unsigned>(s.opponent_team_id));
        out += ",\"captain_slot\":" + std::to_string(static_cast<unsigned>(s.captain_slot));
        out += ",\"home_keeper_slot\":" + std::to_string(static_cast<unsigned>(s.home_keeper_slot));
        out += ",\"away_keeper_slot\":" + std::to_string(static_cast<unsigned>(s.away_keeper_slot));
        out += ",\"halftime_commentary_id\":" + std::to_string(static_cast<unsigned>(s.halftime_commentary_id));
        out += ",\"home_team_en\":\""; classic_campaign_append_json_escaped(out, s.home_team_en);
        out += "\",\"opponent_team_en\":\""; classic_campaign_append_json_escaped(out, s.opponent_team_en);
        out += "\",\"home_team_ar\":\""; classic_campaign_append_json_escaped(out, s.home_team_ar);
        out += "\",\"opponent_team_ar\":\""; classic_campaign_append_json_escaped(out, s.opponent_team_ar);
        out += "\",\"home_team_ja\":\""; classic_campaign_append_json_escaped(out, s.home_team_ja);
        out += "\",\"opponent_team_ja\":\""; classic_campaign_append_json_escaped(out, s.opponent_team_ja);
        out += "\"}";
    }
    out += "]}";
    return out;
}


ClassicDubWavValidationStatus validate_classic_dub_wav_path(
    std::string_view relative_path,
    const std::filesystem::path* pack_root,
    bool check_disk) noexcept {
    if (relative_path.empty()) {
        return ClassicDubWavValidationStatus::empty_path;
    }
    if (relative_path.front() == '/' || relative_path.front() == '\\' ||
        relative_path.back() == ' ' || relative_path.back() == '.') {
        return ClassicDubWavValidationStatus::unsafe_path;
    }
    for (unsigned char c : relative_path) {
        if (c < 0x20u || c == 0x7fu || c == ':') {
            return ClassicDubWavValidationStatus::unsafe_path;
        }
    }
    std::size_t seg_start = 0u;
    while (seg_start <= relative_path.size()) {
        const auto sep = relative_path.find_first_of("/\\", seg_start);
        const std::size_t seg_end = (sep == std::string_view::npos) ? relative_path.size() : sep;
        const auto seg = relative_path.substr(seg_start, seg_end - seg_start);
        if (seg.empty() || seg == "." || seg == "..") {
            return ClassicDubWavValidationStatus::unsafe_path;
        }
        if (sep == std::string_view::npos) {
            break;
        }
        seg_start = sep + 1u;
    }
    if (relative_path.size() < 4u) {
        return ClassicDubWavValidationStatus::invalid_extension;
    }
    const auto ext = relative_path.substr(relative_path.size() - 4u);
    if (ext[0] != '.' ||
        (ext[1] != 'w' && ext[1] != 'W') ||
        (ext[2] != 'a' && ext[2] != 'A') ||
        (ext[3] != 'v' && ext[3] != 'V')) {
        return ClassicDubWavValidationStatus::invalid_extension;
    }
    if (check_disk && pack_root != nullptr) {
        try {
            const auto resolved = resolve_safe_pack_relative_path(*pack_root, relative_path);
            std::error_code ec{};
            if (!std::filesystem::is_regular_file(resolved, ec) || ec) {
                return ClassicDubWavValidationStatus::missing_file;
            }
        } catch (const std::exception&) {
            return ClassicDubWavValidationStatus::unsafe_path;
        }
    }
    return ClassicDubWavValidationStatus::valid;
}

bool is_valid_classic_dub_story_cue(std::string_view cue_id) noexcept {
    if (cue_id.empty()) {
        return false;
    }
    if (parse_classic_audio_cue(cue_id).has_value()) {
        return true;
    }
    if (cue_id.size() > 72u) {
        return false;
    }
    char buf[80];
    std::memcpy(buf, cue_id.data(), cue_id.size());
    std::memcpy(buf + cue_id.size(), "_bgm", 4u);
    return parse_classic_audio_cue(std::string_view(buf, cue_id.size() + 4u)).has_value();
}


void classic_dub_check_trilingual(ClassicDubSelfCheckReport& rep, const ClassicTrilingualText& txt) {
    ++rep.subtitle_line_count;
    const bool en_ok = !txt.en.empty() && is_valid_utf8(txt.en);
    const bool ar_ok = !txt.ar.empty() && is_valid_utf8(txt.ar);
    const bool ja_ok = !txt.ja.empty() && is_valid_utf8(txt.ja);
    rep.localized_en_subtitles += en_ok ? 1u : 0u;
    rep.localized_ja_subtitles += ja_ok ? 1u : 0u;
    if (ar_ok) {
        ++rep.localized_ar_subtitles;
        if (!shape_arabic_utf8(txt.ar).empty() &&
            !reorder_bidi_visual_line_utf8(txt.ar, true).empty()) {
            ++rep.ar_rtl_shaped_subtitles;
        }
    }
    if (!en_ok || !ar_ok || !ja_ok) {
        ++rep.missing_subtitle_count;
    }
}

ClassicDubSelfCheckReport run_classic_dub_self_check(
    const ClassicAudioMixer& audio_mixer,
    const ClassicStoryScript& story_script,
    const ClassicNameBankOverride* en_names,
    const ClassicNameBankOverride* ar_names,
    const ClassicNameBankOverride* ja_names) {
    ClassicDubSelfCheckReport rep{};
    std::uint64_t h = 14695981039346656037ULL;
    h = classic_campaign_fnv_step(h, "captain.classic.dub_self_check.v1");

    const auto& cues = all_classic_audio_cues();
    rep.audio_cue_count = cues.size();
    for (const auto cue : cues) {
        const auto cid = classic_audio_cue_id(cue);
        const auto parsed = parse_classic_audio_cue(cid);
        const auto info = audio_mixer.track_info(cue);
        if (cid.empty() || !parsed || *parsed != cue || info.total_samples == 0u) {
            ++rep.invalid_cue_count;
        }
        if (audio_mixer.has_override(cue)) {
            ++rep.overridden_wav_cue_count;
        } else {
            ++rep.synth_fallback_cue_count;
        }
        h = classic_campaign_fnv_step(h, cid.data());
        h = classic_campaign_fnv_u64(h, audio_mixer.has_override(cue) ? 1ULL : 0ULL);
    }

    if (const auto pack_info = audio_mixer.loaded_pack_info()) {
        if (!pack_info->manifest_path.empty()) {
            const auto pack_root = pack_info->manifest_path.parent_path();
            std::ifstream in(pack_info->manifest_path, std::ios::binary);
            if (!in) {
                ++rep.missing_wav_file_count;
            } else {
                try {
                    const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                    const auto manifest = parse_audio_pack_manifest_json(raw);
                    rep.declared_wav_path_count = manifest.track_overrides.size();
                    for (const auto& entry : manifest.track_overrides) {
                        const auto st = validate_classic_dub_wav_path(entry.relative_path, &pack_root, true);
                        if (st == ClassicDubWavValidationStatus::missing_file) {
                            ++rep.missing_wav_file_count;
                        } else if (st != ClassicDubWavValidationStatus::valid) {
                            ++rep.unsafe_wav_path_count;
                        }
                        h = classic_campaign_fnv_step(h, entry.relative_path.c_str());
                    }
                } catch (const std::exception&) {
                    ++rep.unsafe_wav_path_count;
                }
            }
        }
    }

    for (const auto& scene : story_script.scenes) {
        if (!scene.default_bgm_cue.empty()) {
            ++rep.story_audio_cue_count;
            if (!is_valid_classic_dub_story_cue(scene.default_bgm_cue)) ++rep.unresolved_story_cue_count;
            h = classic_campaign_fnv_step(h, scene.default_bgm_cue.c_str());
        }
        for (const auto& line : scene.lines) {
            if (!line.bgm_cue.empty()) {
                ++rep.story_audio_cue_count;
                if (!is_valid_classic_dub_story_cue(line.bgm_cue)) ++rep.unresolved_story_cue_count;
            }
            if (!line.sfx_cue.empty()) {
                ++rep.story_audio_cue_count;
                if (!is_valid_classic_dub_story_cue(line.sfx_cue)) ++rep.unresolved_story_cue_count;
            }
            classic_dub_check_trilingual(rep, line.speaker);
            classic_dub_check_trilingual(rep, line.body);
            for (const auto& ch : line.choices) classic_dub_check_trilingual(rep, ch.label);
        }
    }
    for (std::uint8_t s0 = 0u; s0 < 34u; ++s0) {
        const auto sum = classic_stage_story_summary(s0);
        classic_dub_check_trilingual(rep, sum.interlude_title);
        classic_dub_check_trilingual(rep, sum.interlude_line);
    }

    for (std::uint8_t actor_id = 1u; actor_id <= 63u; ++actor_id) {
        const auto en_n = classic_player_type_name(actor_id, ClassicLanguage::english, en_names);
        const auto ar_n = classic_player_type_name(actor_id, ClassicLanguage::arabic, ar_names);
        const auto ja_n = classic_player_type_name(actor_id, ClassicLanguage::japanese, ja_names);
        if (en_n.empty() || ar_n.empty() || ja_n.empty()) {
            ++rep.missing_actor_dub_count;
        }
        if (ar_names && ar_names->find(actor_id) != ar_names->end()) {
            ++rep.overridden_ar_dub_names;
        }
        h = classic_campaign_fnv_u64(h, actor_id);
        h = classic_campaign_fnv_u64(h, en_n.size() + ar_n.size() * 7u + ja_n.size() * 13u);
    }

    h = classic_campaign_fnv_u64(h, rep.subtitle_line_count);
    h = classic_campaign_fnv_u64(h, rep.story_audio_cue_count);
    h = classic_campaign_fnv_u64(h, rep.overridden_ar_dub_names);

    rep.all_checks_passed =
        rep.invalid_cue_count == 0u &&
        rep.unresolved_story_cue_count == 0u &&
        rep.unsafe_wav_path_count == 0u &&
        rep.missing_wav_file_count == 0u &&
        rep.missing_subtitle_count == 0u &&
        rep.missing_actor_dub_count == 0u &&
        rep.ar_rtl_shaped_subtitles == rep.localized_ar_subtitles;
    rep.dub_digest = classic_campaign_fnv_u64(h, rep.all_checks_passed ? 1ULL : 0ULL);
    return rep;
}

std::string format_classic_dub_self_check_json(const ClassicDubSelfCheckReport& rep) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(640u);
    out += "{\"schema\":\"captain.classic.dub_self_check.v1\",\"all_checks_passed\":";
    out += (rep.all_checks_passed ? "true" : "false");
    const std::size_t vals[18] = {
        rep.audio_cue_count, rep.invalid_cue_count, rep.story_audio_cue_count,
        rep.unresolved_story_cue_count, rep.overridden_wav_cue_count, rep.synth_fallback_cue_count,
        rep.declared_wav_path_count, rep.unsafe_wav_path_count, rep.missing_wav_file_count,
        rep.subtitle_line_count, rep.localized_en_subtitles, rep.localized_ar_subtitles,
        rep.localized_ja_subtitles, rep.ar_rtl_shaped_subtitles, rep.missing_subtitle_count,
        rep.actor_dub_slot_count, rep.missing_actor_dub_count, rep.overridden_ar_dub_names
    };
    static constexpr const char* kKeys[18] = {
        ",\"audio_cue_count\":", ",\"invalid_cue_count\":", ",\"story_audio_cue_count\":",
        ",\"unresolved_story_cue_count\":", ",\"overridden_wav_cue_count\":", ",\"synth_fallback_cue_count\":",
        ",\"declared_wav_path_count\":", ",\"unsafe_wav_path_count\":", ",\"missing_wav_file_count\":",
        ",\"subtitle_line_count\":", ",\"localized_en_subtitles\":", ",\"localized_ar_subtitles\":",
        ",\"localized_ja_subtitles\":", ",\"ar_rtl_shaped_subtitles\":", ",\"missing_subtitle_count\":",
        ",\"actor_dub_slot_count\":", ",\"missing_actor_dub_count\":", ",\"overridden_ar_dub_names\":"
    };
    for (std::size_t i = 0u; i < 18u; ++i) {
        out += kKeys[i];
        out += std::to_string(vals[i]);
    }
    out += ",\"dub_digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.push_back(kHex[(rep.dub_digest >> (b * 4)) & 0xfu]);
    }
    out += "\"}";
    return out;
}


ClassicContextualLegendStripView build_classic_contextual_legend_strip(
    ClassicContextualLegendContext ctx,
    ClassicLanguage lang,
    bool alt_flag) {
    ClassicContextualLegendStripView out{};
    const bool rtl = is_classic_rtl(lang);
    out.context = ctx;
    out.right_to_left = rtl;

    struct LegendSpec {
        const char* key;
        std::wstring_view label;
        bool primary;
    };

    std::array<LegendSpec, 5> specs{};
    std::size_t count = 4u;
    switch (ctx) {
        case ClassicContextualLegendContext::title:
            count = 5u;
            specs = {{
                {"Enter/A", ClassicHostOfflineExtras::extras_pick(lang, L"Start", L"\u0628\u062F\u0621", L"\u958B\u59CB"), true},
                {"Tab/Sel", ClassicHostOfflineExtras::extras_pick(lang, L"Codex", L"\u0627\u0644\u0633\u062C\u0644", L"\u56F3\u9451"), false},
                {"L/R", ClassicHostOfflineExtras::extras_pick(lang, L"Stage", L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629", L"\u6BB5\u968E"), false},
                {"F6/Y", ClassicHostOfflineExtras::extras_pick(lang, L"Shader", L"\u0627\u0644\u0645\u0638\u0647\u0631", L"\u63CF\u753B"), false},
                {"Esc/B", ClassicHostOfflineExtras::extras_pick(lang, L"Back", L"\u0631\u062C\u0648\u0639", L"\u623B\u308B"), false},
            }};
            break;
        case ClassicContextualLegendContext::tactics:
            count = 4u;
            specs = {{
                {"Enter/A", ClassicHostOfflineExtras::extras_pick(lang, L"Apply", L"\u062A\u0637\u0628\u064A\u0642", L"\u6C7A\u5B9A"), true},
                {"Tab/LB", ClassicHostOfflineExtras::extras_pick(lang, L"Tab", L"\u0627\u0644\u062A\u0628\u0648\u064A\u0628", L"\u30BF\u30D6"), false},
                {"Arrows/DPad", ClassicHostOfflineExtras::extras_pick(lang, L"Select", L"\u0627\u062E\u062A\u064A\u0627\u0631", L"\u9078\u629E"), false},
                {"T/B", ClassicHostOfflineExtras::extras_pick(lang, L"Close", L"\u0625\u063A\u0644\u0627\u0642", L"\u9589\u3058\u308B"), false},
                {},
            }};
            break;
        case ClassicContextualLegendContext::replay_theater:
            count = 4u;
            specs = {{
                {"Space/A", ClassicHostOfflineExtras::extras_pick(lang, L"Play", L"\u062A\u0634\u063A\u064A\u0644", L"\u518D\u751F"), true},
                {"L/R/DPad", ClassicHostOfflineExtras::extras_pick(lang, L"Scrub", L"\u062A\u0645\u0631\u064A\u0631", L"\u79FB\u52D5"), false},
                {"G/Y", ClassicHostOfflineExtras::extras_pick(lang, L"Goal", L"\u0627\u0644\u0647\u062F\u0641", L"\u5F97\u70B9"), false},
                {"F11/B", ClassicHostOfflineExtras::extras_pick(lang, L"Exit", L"\u062E\u0631\u0648\u062C", L"\u7D42\u4E86"), false},
                {},
            }};
            break;
        case ClassicContextualLegendContext::password:
            count = 4u;
            specs = {{
                {"Enter/St", ClassicHostOfflineExtras::extras_pick(lang, L"Confirm", L"\u062A\u0623\u0643\u064A\u062F", L"\u78BA\u5B9A"), true},
                {"Z/A", ClassicHostOfflineExtras::extras_pick(lang, L"Type", L"\u0625\u062F\u062E\u0627\u0644", L"\u5165\u529B"), false},
                {"Arrows/DPad", ClassicHostOfflineExtras::extras_pick(lang, L"Slot", L"\u062E\u0627\u0646\u0629", L"\u4F4D\u7F6E"), false},
                {"Esc/B", ClassicHostOfflineExtras::extras_pick(lang, L"Close", L"\u0625\u063A\u0644\u0627\u0642", L"\u9589\u3058\u308B"), false},
                {},
            }};
            break;
        case ClassicContextualLegendContext::save_browser:
            count = 4u;
            // Column layout matches ClassicSaveBrowserDecorView so primary Load/Save stays aligned.
            specs = {{
                {"Enter/A", ClassicHostOfflineExtras::extras_pick(lang, L"Load", L"\u062A\u062D\u0645\u064A\u0644", L"\u8AAD\u8FBC"), alt_flag},
                {"F5/X", ClassicHostOfflineExtras::extras_pick(lang, L"Save", L"\u062D\u0641\u0638", L"\u4FDD\u5B58"), !alt_flag},
                {"Del/Y", ClassicHostOfflineExtras::extras_pick(lang, L"Delete", L"\u062D\u0630\u0641", L"\u524A\u9664"), false},
                {"Esc/B", ClassicHostOfflineExtras::extras_pick(lang, L"Back", L"\u0631\u062C\u0648\u0639", L"\u623B\u308B"), false},
                {},
            }};
            break;
        case ClassicContextualLegendContext::pk_hud:
            count = 4u;
            specs = {{
                {"Z/A", ClassicHostOfflineExtras::extras_pick(lang, L"Kick/Dive", L"\u062A\u0635\u0648\u064A\u0628", L"\u8E74\u30FB\u9632"), true},
                {"L/R/DPad", ClassicHostOfflineExtras::extras_pick(lang, L"Aim", L"\u062A\u0648\u062C\u064A\u0647", L"\u72D9\u3044"), false},
                {"Enter/St", ClassicHostOfflineExtras::extras_pick(lang, L"Fast", L"\u0633\u0631\u064A\u0639", L"\u5373\u6C7A"), false},
                {"F1/Sel", ClassicHostOfflineExtras::extras_pick(lang, L"Help", L"\u062A\u062D\u0643\u0645", L"\u64CD\u4F5C"), false},
                {},
            }};
            break;
    }

    out.active_pill_count = count;
    for (std::size_t col = 0u; col < count; ++col) {
        const auto& sp = specs[rtl ? (count - 1u - col) : col];
        auto& dst = out.pills[col];
        dst.key_tag.assign(sp.key, sp.key + std::strlen(sp.key));
        dst.label.assign(sp.label);
        dst.primary = sp.primary;
        if (rtl) {
            dst.formatted_text.assign(dst.label);
            dst.formatted_text += L" \u00B7 \u202A[";
            dst.formatted_text += dst.key_tag;
            dst.formatted_text += L"]\u202C";
        } else {
            dst.formatted_text.assign(L"[");
            dst.formatted_text += dst.key_tag;
            dst.formatted_text += L"] ";
            dst.formatted_text += dst.label;
        }
        if (!out.summary_line.empty()) {
            out.summary_line += L"  |  ";
        }
        out.summary_line += dst.formatted_text;
    }
    return out;
}

ClassicHostSafeStageMetrics compute_classic_host_safe_stage_metrics(
    int canvas_w,
    int canvas_h,
    bool rtl,
    bool rebirth_fx) noexcept {
    ClassicHostSafeStageMetrics out{};
    out.right_to_left = rtl;
    out.widescreen = (canvas_w > 1000);
    const int margin = (canvas_w >= 1200) ? 26 : 24;
    const int gutter = 25;
    const int hud_top = (canvas_h >= 760) ? 144 : std::max(120, canvas_h / 5);
    const int footer_h = 26;
    const int footer_y = canvas_h - margin - footer_h;
    const int avail_h = std::max(120, footer_y - 12 - hud_top);
    int sidebar_w = (out.widescreen && rebirth_fx) ? 363 : 308;
    int pitch_w = std::max(120, canvas_w - margin * 2 - gutter - sidebar_w);
    if (out.widescreen) {
        const int cap_w = rebirth_fx ? std::min(1260, (canvas_w * 68) / 100) : std::min(1280, (canvas_w * 70) / 100);
        if (pitch_w > cap_w) {
            pitch_w = cap_w;
            sidebar_w = std::max(308, canvas_w - margin * 2 - gutter - pitch_w);
        }
    }
    const int pitch_h = std::min(avail_h, std::max(90, (pitch_w * 3) / 5));
    const int pitch_x = rtl ? (margin + sidebar_w + gutter) : margin;
    const int sidebar_x = rtl ? margin : (pitch_x + pitch_w + gutter);
    out.safe_bounds = ClassicSafeAreaRect{16, 16, std::max(0, canvas_w - 32), std::max(0, canvas_h - 32)};
    out.pitch_rect = ClassicSafeAreaRect{pitch_x, hud_top, pitch_w, pitch_h};
    out.sidebar_rect = ClassicSafeAreaRect{sidebar_x, hud_top, sidebar_w, pitch_h};
    out.footer_rect = ClassicSafeAreaRect{margin, footer_y, canvas_w - margin * 2, footer_h};
    return out;
}

void classic_ui_layout_hash_rect(std::uint64_t& h, const ClassicSafeAreaRect& r) noexcept {
    h = classic_campaign_fnv_u64(h, static_cast<std::uint64_t>(static_cast<std::uint32_t>(r.x)));
    h = classic_campaign_fnv_u64(h, static_cast<std::uint64_t>(static_cast<std::uint32_t>(r.y)));
    h = classic_campaign_fnv_u64(h, static_cast<std::uint64_t>(static_cast<std::uint32_t>(r.width)));
    h = classic_campaign_fnv_u64(h, static_cast<std::uint64_t>(static_cast<std::uint32_t>(r.height)));
}

bool classic_ui_layout_is_reflected(
    const ClassicSafeAreaRect& a,
    const ClassicSafeAreaRect& b,
    const ClassicSafeAreaRect& canvas) noexcept {
    return b.x == 2 * canvas.x + canvas.width - a.x - a.width &&
           a.y == b.y && a.width == b.width && a.height == b.height;
}

ClassicUiLayoutSelfCheckReport run_classic_ui_layout_self_check() {
    ClassicUiLayoutSelfCheckReport rep{};
    struct ResSpec {
        int w;
        int h;
    };
    static constexpr std::array<ResSpec, 4> kResolutions{{
        {960, 720},
        {1200, 760},
        {1280, 720},
        {1920, 1080},
    }};
    static constexpr std::array<ClassicLanguage, 3> kLanguages{{
        ClassicLanguage::english,
        ClassicLanguage::arabic,
        ClassicLanguage::japanese,
    }};
    static constexpr std::array<agy::WidescreenLayoutMode, 3> kLayoutModes{{
        agy::WidescreenLayoutMode::Classic4x3,
        agy::WidescreenLayoutMode::Widescreen16x9ExpandedPitch,
        agy::WidescreenLayoutMode::Widescreen16x9SideHud,
    }};
    static constexpr std::array<agy::CinemaFramingMode, 2> kCinemaModes{{
        agy::CinemaFramingMode::Framed4x3WithSideArt,
        agy::CinemaFramingMode::Panoramic16x9SafeZone,
    }};
    static constexpr std::array<ClassicContextualLegendContext, 6> kLegendContexts{{
        ClassicContextualLegendContext::title,
        ClassicContextualLegendContext::tactics,
        ClassicContextualLegendContext::replay_theater,
        ClassicContextualLegendContext::password,
        ClassicContextualLegendContext::save_browser,
        ClassicContextualLegendContext::pk_hud,
    }};

    rep.resolution_count = kResolutions.size();
    rep.language_count = kLanguages.size();
    std::uint64_t h = 14695981039346656037ULL;
    h = classic_campaign_fnv_step(h, "captain.classic.ui_layout_self_check.v1");

    for (const auto& res : kResolutions) {
        const ClassicSafeAreaRect win_rect{0, 0, res.w, res.h};
        for (const auto mode : kLayoutModes) {
            agy::WidescreenLayoutConfig cfg{};
            cfg.mode = mode;
            const auto ltr_lay = agy::compute_widescreen_layout(res.w, res.h, cfg, false);
            for (const auto lang : kLanguages) {
                ++rep.layout_case_count;
                const bool rtl = is_classic_rtl(lang);
                const auto lay = agy::compute_widescreen_layout(res.w, res.h, cfg, rtl);
                const ClassicSafeAreaRect content = classic_safe_area_from_wide(lay.content);
                if (!classic_safe_area_rect_contains(win_rect, content)) {
                    ++rep.safe_area_violation_count;
                }
                const std::array<ClassicSafeAreaRect, 4> regions{{
                    classic_safe_area_from_wide(lay.pitch_viewport),
                    classic_safe_area_from_wide(lay.scoreboard_hud),
                    classic_safe_area_from_wide(lay.radar_panel),
                    classic_safe_area_from_wide(lay.action_menu_dock),
                }};
                for (std::size_t i = 0u; i < regions.size(); ++i) {
                    classic_ui_layout_hash_rect(h, regions[i]);
                    if (!classic_safe_area_rect_contains(content, regions[i])) {
                        ++rep.safe_area_violation_count;
                    }
                    for (std::size_t j = i + 1u; j < regions.size(); ++j) {
                        if (classic_safe_area_rects_overlap(regions[i], regions[j])) {
                            ++rep.overlap_violation_count;
                        }
                    }
                }
                if (rtl) {
                    const std::array<ClassicSafeAreaRect, 4> ltr_regions{{
                        classic_safe_area_from_wide(ltr_lay.pitch_viewport),
                        classic_safe_area_from_wide(ltr_lay.scoreboard_hud),
                        classic_safe_area_from_wide(ltr_lay.radar_panel),
                        classic_safe_area_from_wide(ltr_lay.action_menu_dock),
                    }};
                    for (std::size_t i = 0u; i < regions.size(); ++i) {
                        if (!classic_ui_layout_is_reflected(ltr_regions[i], regions[i], content)) {
                            ++rep.rtl_mirror_violation_count;
                        }
                    }
                }
            }
        }

        for (const auto cmode : kCinemaModes) {
            agy::WidescreenLayoutConfig cfg{};
            cfg.mode = agy::WidescreenLayoutMode::Widescreen16x9ExpandedPitch;
            cfg.cinema_mode = cmode;
            const auto ltr_cin = agy::compute_widescreen_layout(res.w, res.h, cfg, false);
            for (const auto lang : kLanguages) {
                ++rep.cinema_case_count;
                const bool rtl = is_classic_rtl(lang);
                const auto lay = agy::compute_widescreen_layout(res.w, res.h, cfg, rtl);
                const ClassicSafeAreaRect vp = classic_safe_area_from_wide(lay.cinema.viewport);
                const ClassicSafeAreaRect sa = classic_safe_area_from_wide(lay.cinema.safe_action);
                const ClassicSafeAreaRect st = classic_safe_area_from_wide(lay.cinema.safe_title);
                const ClassicSafeAreaRect dlg = classic_safe_area_from_wide(lay.cinema.dialogue);
                const ClassicSafeAreaRect prt = classic_safe_area_from_wide(lay.cinema.portrait);
                if (!classic_safe_area_rect_contains(vp, sa) ||
                    !classic_safe_area_rect_contains(sa, st) ||
                    !classic_safe_area_rect_contains(st, dlg) ||
                    !classic_safe_area_rect_contains(st, prt)) {
                    ++rep.safe_area_violation_count;
                }
                if (classic_safe_area_rects_overlap(dlg, prt)) {
                    ++rep.overlap_violation_count;
                }
                if (rtl) {
                    const ClassicSafeAreaRect ltr_vp = classic_safe_area_from_wide(ltr_cin.cinema.viewport);
                    if (!classic_ui_layout_is_reflected(classic_safe_area_from_wide(ltr_cin.cinema.portrait), prt, ltr_vp) ||
                        !classic_ui_layout_is_reflected(classic_safe_area_from_wide(ltr_cin.cinema.dialogue), dlg, ltr_vp)) {
                        ++rep.rtl_mirror_violation_count;
                    }
                }
                classic_ui_layout_hash_rect(h, st);
                classic_ui_layout_hash_rect(h, dlg);
                classic_ui_layout_hash_rect(h, prt);
            }
        }

        for (const bool rebirth : {false, true}) {
            const auto ltr_host = compute_classic_host_safe_stage_metrics(res.w, res.h, false, rebirth);
            for (const auto lang : kLanguages) {
                ++rep.host_stage_case_count;
                const bool rtl = is_classic_rtl(lang);
                const auto host = compute_classic_host_safe_stage_metrics(res.w, res.h, rtl, rebirth);
                if (!classic_safe_area_rect_contains(host.safe_bounds, host.pitch_rect) ||
                    !classic_safe_area_rect_contains(host.safe_bounds, host.sidebar_rect) ||
                    !classic_safe_area_rect_contains(host.safe_bounds, host.footer_rect)) {
                    ++rep.safe_area_violation_count;
                }
                if (classic_safe_area_rects_overlap(host.pitch_rect, host.sidebar_rect) ||
                    classic_safe_area_rects_overlap(host.pitch_rect, host.footer_rect) ||
                    classic_safe_area_rects_overlap(host.sidebar_rect, host.footer_rect)) {
                    ++rep.overlap_violation_count;
                }
                if (rtl) {
                    const ClassicSafeAreaRect full_canvas{0, 0, res.w, res.h};
                    if (!classic_ui_layout_is_reflected(ltr_host.pitch_rect, host.pitch_rect, full_canvas) ||
                        !classic_ui_layout_is_reflected(ltr_host.sidebar_rect, host.sidebar_rect, full_canvas)) {
                        ++rep.rtl_mirror_violation_count;
                    }
                }
                classic_ui_layout_hash_rect(h, host.pitch_rect);
                classic_ui_layout_hash_rect(h, host.sidebar_rect);
                classic_ui_layout_hash_rect(h, host.footer_rect);
            }
        }
    }

    for (const auto ctx : kLegendContexts) {
        const auto en_strip = build_classic_contextual_legend_strip(ctx, ClassicLanguage::english, false);
        for (const auto lang : kLanguages) {
            ++rep.legend_case_count;
            const auto strip = build_classic_contextual_legend_strip(ctx, lang, false);
            if (strip.active_pill_count < 4u || strip.summary_line.empty()) {
                ++rep.missing_legend_count;
            }
            for (std::size_t col = 0u; col < strip.active_pill_count; ++col) {
                const auto& p = strip.pills[col];
                if (p.key_tag.empty() || p.label.empty() || p.formatted_text.empty()) {
                    ++rep.missing_legend_count;
                }
                if (lang == ClassicLanguage::arabic) {
                    if (p.formatted_text.find(L"\u202A[") == std::wstring::npos ||
                        p.formatted_text.find(L"]\u202C") == std::wstring::npos ||
                        p.key_tag != en_strip.pills[strip.active_pill_count - 1u - col].key_tag) {
                        ++rep.rtl_mirror_violation_count;
                    }
                }
                h = classic_campaign_fnv_u64(h, p.label.size() + p.key_tag.size() * 11u + col * 3u);
            }
        }
    }

    rep.all_checks_passed =
        rep.overlap_violation_count == 0u &&
        rep.safe_area_violation_count == 0u &&
        rep.rtl_mirror_violation_count == 0u &&
        rep.missing_legend_count == 0u &&
        rep.layout_case_count == 36u &&
        rep.cinema_case_count == 24u &&
        rep.host_stage_case_count == 24u &&
        rep.legend_case_count == 18u;
    rep.layout_digest = classic_campaign_fnv_u64(h, rep.all_checks_passed ? 1ULL : 0ULL);
    return rep;
}

std::string format_classic_ui_layout_self_check_json(const ClassicUiLayoutSelfCheckReport& rep) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(512u);
    out += "{\"schema\":\"captain.classic.ui_layout_self_check.v1\",\"all_checks_passed\":";
    out += (rep.all_checks_passed ? "true" : "false");
    const std::size_t vals[10] = {
        rep.resolution_count, rep.language_count, rep.layout_case_count,
        rep.cinema_case_count, rep.host_stage_case_count, rep.legend_case_count,
        rep.overlap_violation_count, rep.safe_area_violation_count,
        rep.rtl_mirror_violation_count, rep.missing_legend_count
    };
    static constexpr const char* kKeys[10] = {
        ",\"resolution_count\":", ",\"language_count\":", ",\"layout_case_count\":",
        ",\"cinema_case_count\":", ",\"host_stage_case_count\":", ",\"legend_case_count\":",
        ",\"overlap_violation_count\":", ",\"safe_area_violation_count\":",
        ",\"rtl_mirror_violation_count\":", ",\"missing_legend_count\":"
    };
    for (std::size_t i = 0u; i < 10u; ++i) {
        out += kKeys[i];
        out += std::to_string(vals[i]);
    }
    out += ",\"layout_digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.push_back(kHex[(rep.layout_digest >> (b * 4)) & 0xfu]);
    }
    out += "\"}";
    return out;
}

bool is_classic_json_object_balanced(std::string_view json) noexcept {
    if (json.size() < 2u || json.front() != '{' || json.back() != '}') {
        return false;
    }
    bool in_string = false;
    bool escaped = false;
    int brace_depth = 0;
    int bracket_depth = 0;
    for (std::size_t i = 0u; i < json.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(json[i]);
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (ch == '\\') {
                escaped = true;
            } else if (ch == '"') {
                in_string = false;
            } else if (ch < 0x20u) {
                return false;
            }
            continue;
        }
        if (ch == '"') {
            in_string = true;
        } else if (ch == '{') {
            ++brace_depth;
        } else if (ch == '}') {
            --brace_depth;
            if (brace_depth < 0) {
                return false;
            }
            if (brace_depth == 0 && i + 1u != json.size()) {
                return false;
            }
        } else if (ch == '[') {
            ++bracket_depth;
        } else if (ch == ']') {
            --bracket_depth;
            if (bracket_depth < 0) {
                return false;
            }
        }
    }
    return !in_string && !escaped && brace_depth == 0 && bracket_depth == 0;
}

bool validate_classic_all_self_checks_json(std::string_view json, std::string& error) {
    if (!is_classic_json_object_balanced(json)) {
        error = "Malformed or unbalanced composite self-check JSON";
        return false;
    }
    if (json.find("\"schema\":\"captain.classic.all_self_checks.v1\"") == std::string_view::npos) {
        error = "Missing schema captain.classic.all_self_checks.v1";
        return false;
    }
    if (json.find("\"all_checks_passed\":") == std::string_view::npos ||
        json.find("\"checks_passed\":{") == std::string_view::npos) {
        error = "Missing aggregate pass summary fields";
        return false;
    }
    const auto dpos = json.find("\"unified_digest\":\"0x");
    if (dpos == std::string_view::npos) {
        error = "Missing unified_digest";
        return false;
    }
    const std::size_t hex_start = dpos + 20u;
    if (hex_start + 17u > json.size() || json[hex_start + 16u] != '"') {
        error = "Invalid unified_digest format";
        return false;
    }
    for (std::size_t i = 0u; i < 16u; ++i) {
        const char c = json[hex_start + i];
        const bool is_hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        if (!is_hex) {
            error = "Non-hex character in unified_digest";
            return false;
        }
    }
    static constexpr const char* kRequiredSections[] = {
        "\"sprite_pack\":{",
        "\"audio_pack\":{",
        "\"mod_pack\":{",
        "\"story\":{",
        "\"campaign\":{",
        "\"dub\":{",
        "\"ui_layout\":{",
        "\"first_run\":{",
        "\"audio_director\":{",
        "\"anim_timeline\":{"
    };
    for (const char* sec : kRequiredSections) {
        if (json.find(sec) == std::string_view::npos) {
            error = std::string("Missing composite self-check section ") + sec;
            return false;
        }
    }
    error.clear();
    return true;
}

ClassicAllSelfChecksReport build_classic_all_self_checks_report(
    const ClassicSpritePackRenderer* sprite_renderer,
    const ClassicAudioMixer& audio_mixer,
    std::string mod_pack_json,
    const ClassicStoryScript& story_script,
    const MatchContent& content,
    const MatchRuntimeState& state,
    ClassicViewportAspect aspect,
    ClassicCameraMode camera_mode,
    bool rtl_hud,
    const ClassicNameBankOverride* custom_names,
    const ClassicNameBankOverride* custom_en_names,
    const ClassicNameBankOverride* custom_ja_names) {
    ClassicAllSelfChecksReport out{};

    ClassicSpritePackRenderer empty_fallback;
    const ClassicSpritePackRenderer& effective_spr =
        sprite_renderer != nullptr ? *sprite_renderer : empty_fallback;
    const ClassicViewportSpec spec{aspect, camera_mode, 1, rtl_hud, false, true};
    const auto sprite_rep = run_classic_sprite_pack_self_check(
        effective_spr, state, spec, 10u, "determined", "shot", 64u);
    const auto char_status = summarize_character_assets_status(sprite_renderer);
    const std::string sprite_json = format_classic_sprite_pack_self_check_json(sprite_rep, char_status);
    out.sprite_pack_ok =
        sprite_rep.bgra_rgba_roundtrip_exact &&
        sprite_rep.frame_hashes_rgba[0] != 0u &&
        char_status.unresolved_character_asset_count == 0u &&
        is_classic_json_object_balanced(sprite_json);

    const auto audio_rep = run_classic_audio_pack_self_check(audio_mixer);
    const std::string audio_json = format_classic_audio_pack_self_check_json(audio_rep);
    out.audio_pack_ok =
        audio_rep.peak_limit_valid &&
        audio_rep.deterministic_pcm_match &&
        audio_rep.unresolved_cue_count == 0u &&
        is_classic_json_object_balanced(audio_json);

    out.mod_pack_ok =
        is_classic_json_object_balanced(mod_pack_json) &&
        mod_pack_json.find("\"all_checks_passed\":true") != std::string::npos;

    const auto story_rep = run_classic_story_self_check(story_script);
    const std::string story_json = format_classic_story_self_check_json(story_rep);
    out.story_ok =
        story_rep.all_checks_passed &&
        is_classic_json_object_balanced(story_json);

    const auto campaign_rep = run_classic_campaign_self_check(content, custom_names);
    const std::string campaign_json = format_classic_campaign_self_check_json(campaign_rep);
    out.campaign_ok =
        campaign_rep.all_checks_passed &&
        is_classic_json_object_balanced(campaign_json);

    const auto dub_rep = run_classic_dub_self_check(
        audio_mixer, story_script, custom_en_names, custom_names, custom_ja_names);
    const std::string dub_json = format_classic_dub_self_check_json(dub_rep);
    out.dub_ok =
        dub_rep.all_checks_passed &&
        is_classic_json_object_balanced(dub_json);

    const auto ui_layout_rep = run_classic_ui_layout_self_check();
    const std::string ui_layout_json = format_classic_ui_layout_self_check_json(ui_layout_rep);
    out.ui_layout_ok =
        ui_layout_rep.all_checks_passed &&
        is_classic_json_object_balanced(ui_layout_json);

    const std::string first_run_json = run_classic_pc_first_run_self_check_json();
    out.first_run_ok =
        is_classic_json_object_balanced(first_run_json) &&
        first_run_json.find("\"all_checks_passed\":true") != std::string::npos;

    const std::string audio_director_json = run_classic_audio_director_self_check_json();
    out.audio_director_ok =
        is_classic_json_object_balanced(audio_director_json) &&
        audio_director_json.find("\"all_checks_passed\":true") != std::string::npos;

    const std::string anim_timeline_json = run_classic_anim_timeline_self_check_json();
    out.anim_timeline_ok =
        is_classic_json_object_balanced(anim_timeline_json) &&
        anim_timeline_json.find("\"all_checks_passed\":true") != std::string::npos;

    out.all_checks_passed =
        out.sprite_pack_ok &&
        out.audio_pack_ok &&
        out.mod_pack_ok &&
        out.story_ok &&
        out.campaign_ok &&
        out.dub_ok &&
        out.ui_layout_ok &&
        out.first_run_ok &&
        out.audio_director_ok &&
        out.anim_timeline_ok;

    std::uint64_t h = 14695981039346656037ULL;
    h = classic_campaign_fnv_step(h, "captain.classic.all_self_checks.v1");
    h = classic_campaign_fnv_u64(h, out.all_checks_passed ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.sprite_pack_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.audio_pack_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.mod_pack_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.story_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.campaign_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.dub_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.ui_layout_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.first_run_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.audio_director_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_u64(h, out.anim_timeline_ok ? 1ULL : 0ULL);
    h = classic_campaign_fnv_step(h, sprite_json.c_str());
    h = classic_campaign_fnv_step(h, audio_json.c_str());
    h = classic_campaign_fnv_step(h, mod_pack_json.c_str());
    h = classic_campaign_fnv_step(h, story_json.c_str());
    h = classic_campaign_fnv_step(h, campaign_json.c_str());
    h = classic_campaign_fnv_step(h, dub_json.c_str());
    h = classic_campaign_fnv_step(h, ui_layout_json.c_str());
    h = classic_campaign_fnv_step(h, first_run_json.c_str());
    h = classic_campaign_fnv_step(h, audio_director_json.c_str());
    h = classic_campaign_fnv_step(h, anim_timeline_json.c_str());
    out.unified_digest = h;

    static constexpr char kHex[] = "0123456789abcdef";
    out.json.reserve(
        sprite_json.size() + audio_json.size() + mod_pack_json.size() +
        story_json.size() + campaign_json.size() + dub_json.size() + ui_layout_json.size() +
        first_run_json.size() + audio_director_json.size() + anim_timeline_json.size() + 512u);
    out.json += "{\"schema\":\"captain.classic.all_self_checks.v1\",\"all_checks_passed\":";
    out.json += (out.all_checks_passed ? "true" : "false");
    out.json += ",\"unified_digest\":\"0x";
    for (int b = 15; b >= 0; --b) {
        out.json.push_back(kHex[(out.unified_digest >> (b * 4)) & 0xfu]);
    }
    out.json += "\",\"checks_passed\":{\"sprite_pack\":";
    out.json += (out.sprite_pack_ok ? "true" : "false");
    out.json += ",\"audio_pack\":";
    out.json += (out.audio_pack_ok ? "true" : "false");
    out.json += ",\"mod_pack\":";
    out.json += (out.mod_pack_ok ? "true" : "false");
    out.json += ",\"story\":";
    out.json += (out.story_ok ? "true" : "false");
    out.json += ",\"campaign\":";
    out.json += (out.campaign_ok ? "true" : "false");
    out.json += ",\"dub\":";
    out.json += (out.dub_ok ? "true" : "false");
    out.json += ",\"ui_layout\":";
    out.json += (out.ui_layout_ok ? "true" : "false");
    out.json += ",\"first_run\":";
    out.json += (out.first_run_ok ? "true" : "false");
    out.json += ",\"audio_director\":";
    out.json += (out.audio_director_ok ? "true" : "false");
    out.json += ",\"anim_timeline\":";
    out.json += (out.anim_timeline_ok ? "true" : "false");
    out.json += "},\"sprite_pack\":";
    out.json += (is_classic_json_object_balanced(sprite_json) ? sprite_json : "{}");
    out.json += ",\"audio_pack\":";
    out.json += (is_classic_json_object_balanced(audio_json) ? audio_json : "{}");
    out.json += ",\"mod_pack\":";
    out.json += (is_classic_json_object_balanced(mod_pack_json) ? mod_pack_json : "{}");
    out.json += ",\"story\":";
    out.json += (is_classic_json_object_balanced(story_json) ? story_json : "{}");
    out.json += ",\"campaign\":";
    out.json += (is_classic_json_object_balanced(campaign_json) ? campaign_json : "{}");
    out.json += ",\"dub\":";
    out.json += (is_classic_json_object_balanced(dub_json) ? dub_json : "{}");
    out.json += ",\"ui_layout\":";
    out.json += (is_classic_json_object_balanced(ui_layout_json) ? ui_layout_json : "{}");
    out.json += ",\"first_run\":";
    out.json += (is_classic_json_object_balanced(first_run_json) ? first_run_json : "{}");
    out.json += ",\"audio_director\":";
    out.json += (is_classic_json_object_balanced(audio_director_json) ? audio_director_json : "{}");
    out.json += ",\"anim_timeline\":";
    out.json += (is_classic_json_object_balanced(anim_timeline_json) ? anim_timeline_json : "{}");
    out.json += "}";
    return out;
}

// ---------------------------------------------------------------------------
// Shift-3 Single-Player Self-Checks & PIMPL Host Runtime
// ---------------------------------------------------------------------------

std::string run_classic_host_sp_campaign_self_check_json() {
    return run_classic_sp_campaign_self_check_json();
}

std::string run_classic_host_tutorial_self_check_json() {
    return run_classic_tutorial_self_check_json();
}

std::string run_classic_host_achievements_self_check_json() {
    return run_classic_achievements_self_check_json();
}

std::string run_classic_host_sp_menu_polish_self_check_json() {
    return run_classic_sp_menu_polish_self_check_json();
}

std::string run_classic_host_weather_cycle_self_check_json() {
    return run_classic_weather_cycle_self_check_json();
}

std::string run_classic_host_first_run_config_self_check_json() {
    return run_classic_pc_first_run_self_check_json();
}

std::string run_classic_host_audio_director_self_check_json() {
    return run_classic_audio_director_self_check_json();
}

std::string run_classic_host_anim_timeline_self_check_json() {
    return run_classic_anim_timeline_self_check_json();
}

ClassicHostZeroCliDefaults resolve_classic_host_zero_cli_defaults(const char* argv0_utf8) {
    ClassicHostZeroCliDefaults out{};
    const char* safe_argv0 = (argv0_utf8 != nullptr && argv0_utf8[0] != '\0') ? argv0_utf8 : "captain-classic";
    const ClassicPcFirstRunStartupPlan plan = resolve_classic_first_run_startup(1, &safe_argv0);
    out.resolved = true;
    out.has_playable_pack = plan.discovery.has_playable_pack;
    out.show_first_run_welcome = plan.show_first_run_welcome;
    out.weather_physics_opt_in = plan.effective_config.weather_physics_opt_in;
    out.audio_muted = plan.effective_config.muted;
    out.language = plan.effective_config.language;
    if (plan.discovery.cmjpack_path.has_value()) {
        out.content_pack_utf8 = plan.discovery.cmjpack_path->u8string();
    }
    if (plan.discovery.distance_table_path.has_value()) {
        out.distance_table_utf8 = plan.discovery.distance_table_path->u8string();
    }
    if (plan.discovery.velocity_table_path.has_value()) {
        out.velocity_table_utf8 = plan.discovery.velocity_table_path->u8string();
    }
    if (!plan.effective_config.last_mod_pack.empty()) {
        out.mod_pack_utf8 = plan.effective_config.last_mod_pack;
    }
    if (!plan.effective_config.save_dir.empty()) {
        out.save_dir_utf8 = plan.effective_config.save_dir;
    } else if (!plan.discovery.save_root.empty()) {
        out.save_dir_utf8 = plan.discovery.save_root.u8string();
    }
    out.shader_preset = plan.effective_config.shader_preset;
    return out;
}

namespace {

std::wstring sp_pick_wide(
    ClassicLanguage lang,
    const wchar_t* en,
    const wchar_t* ar,
    const wchar_t* ja) {
    return std::wstring(ClassicHostOfflineExtras::extras_pick(lang, en, ar, ja));
}

std::wstring sp_logical_trilingual(const ClassicTrilingualText& txt, ClassicLanguage lang) {
    return classic_story_utf8_to_wide(text_for_language(txt, lang, false));
}

std::wstring classic_ltr(std::wstring_view text, bool rtl) {
    if (!rtl || text.empty()) {
        return std::wstring(text);
    }
    return L"\u200e" + std::wstring(text) + L"\u200e";
}

std::wstring sp_ltr_num(std::int64_t val, bool rtl) {
    return classic_ltr(std::to_wstring(val), rtl);
}

std::wstring sp_highlight_kind_label(ClassicHighlightKind kind, ClassicLanguage lang) {
    switch (kind) {
    case ClassicHighlightKind::goal:
        return sp_pick_wide(lang, L"GOAL", L"\u0647\u062F\u0641", L"\u30B4\u30FC\u30EB");
    case ClassicHighlightKind::special_shot:
        return sp_pick_wide(lang, L"SPECIAL SHOT", L"\u062A\u0633\u062F\u064A\u062F\u0629 \u062E\u0627\u0635\u0629", L"\u5FC5\u6BBA\u30B7\u30E5\u30FC\u30C8");
    case ClassicHighlightKind::keeper_save:
        return sp_pick_wide(lang, L"KEEPER SAVE", L"\u062A\u0635\u062F\u064A \u0627\u0644\u062D\u0627\u0631\u0633", L"GK\u30BB\u30FC\u30D6");
    case ClassicHighlightKind::duel:
    default:
        return sp_pick_wide(lang, L"DUEL", L"\u0645\u0648\u0627\u062C\u0647\u0629", L"\u30C7\u30E5\u30A8\u30EB");
    }
}

bool contains_case_insensitive(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty() || haystack.size() < needle.size()) {
        return false;
    }
    for (std::size_t i = 0u; i + needle.size() <= haystack.size(); ++i) {
        bool match = true;
        for (std::size_t j = 0u; j < needle.size(); ++j) {
            const char a = haystack[i + j];
            const char b = needle[j];
            const char la = (a >= 'A' && a <= 'Z') ? static_cast<char>(a + ('a' - 'A')) : a;
            const char lb = (b >= 'A' && b <= 'Z') ? static_cast<char>(b + ('a' - 'A')) : b;
            if (la != lb) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

} // namespace

struct ClassicHostSpRuntime::Impl {
    ClassicLevelProgressionContent level_curve{make_default_classic_level_curve()};
    ClassicPlayerLevelSidePanel level_panel{};
    ClassicHighlightReplayTracker highlights{};
    ClassicTutorialState tutorial{make_optional_classic_tutorial_state()};
    ClassicAchievementTracker achievements{};
    ClassicSpModBrowserModel mod_browser{};
    ClassicSpBackNavStateMachine back_nav{ClassicSpNavScreen::title};
    ClassicWeatherModPackConfig weather_mod_config{};
    ClassicMatchWeatherForecast weather_forecast{};
    ClassicWeatherCycleSample weather_sample{};

    ClassicMatchAudioDirector audio_director{};
    ClassicSpriteAnimTimelinePlayer anim_player{};
    ClassicUserConfig user_config{make_default_classic_user_config()};
    ClassicUserConfigLoadResult user_config_load{};
    std::optional<std::filesystem::path> explicit_user_config_path{};

    std::optional<std::filesystem::path> save_dir{};
    ClassicLanguage language = ClassicLanguage::english;
    agy::DifficultyProfileId difficulty = agy::DifficultyProfileId::original;

    bool initialized = false;
    bool level_panel_pinned = false;
    bool achievements_gallery_open = false;
    std::size_t achievements_scroll_offset = 0u;
    bool asian_cup_active = false;
    bool has_weather_mod = false;
    bool has_audio_mod = false;
    bool has_anim_mod = false;
    bool weather_physics_enabled = false;
    bool trailed_before_winning = false;
    bool post_match_evaluated = false;
    bool anim_was_duel_mode = false;

    std::uint64_t audio_events_routed = 0u;
    std::uint64_t anim_ticks_advanced = 0u;

    std::uint16_t tutorial_toast_ttl_frames = 0u;
    std::uint16_t achievement_toast_ttl_frames = 0u;
    static constexpr std::uint16_t kToastDurationFrames = 240u;

    Impl() {
        (void)anim_player.load_minimal_synthetic_pack();
        (void)anim_player.play_clip_by_index(0u);
    }

    static std::uint16_t pct_to_q12(std::uint8_t pct) noexcept {
        const std::uint32_t clamped = std::min<std::uint32_t>(pct, 100u);
        return static_cast<std::uint16_t>((clamped * 4096u + 50u) / 100u);
    }

    static std::uint8_t q12_to_pct(std::uint16_t q12) noexcept {
        const std::uint32_t clamped = std::min<std::uint32_t>(q12, 4096u);
        return static_cast<std::uint8_t>((clamped * 100u + 2048u) / 4096u);
    }

    std::filesystem::path resolve_user_config_path(
        const std::optional<std::filesystem::path>& override_path) const {
        if (override_path.has_value() && !override_path->empty()) {
            return *override_path;
        }
        if (explicit_user_config_path.has_value() && !explicit_user_config_path->empty()) {
            return *explicit_user_config_path;
        }
        if (save_dir.has_value() && !save_dir->empty()) {
            return *save_dir / kClassicUserConfigFilename;
        }
        return {};
    }

    void apply_user_config_to_audio_director() noexcept {
        audio_director.set_master_gain_q12(pct_to_q12(user_config.master_volume));
        audio_director.set_sfx_bus_gain_q12(pct_to_q12(user_config.sfx_volume));
        audio_director.set_muted(user_config.muted);
    }

    bool load_user_config_internal(
        const std::optional<std::filesystem::path>& override_path,
        bool sync_runtime_lang_and_weather) {
        if (override_path.has_value() && !override_path->empty()) {
            explicit_user_config_path = *override_path;
        }
        const std::filesystem::path target = resolve_user_config_path(override_path);
        if (target.empty()) {
            user_config = make_default_classic_user_config();
            user_config_load = ClassicUserConfigLoadResult{};
            user_config_load.config = user_config;
            user_config_load.status = ClassicUserConfigError::file_not_found;
            user_config_load.loaded_from_disk = false;
            user_config_load.used_fallback_defaults = true;
        } else {
            user_config_load = load_classic_user_config_with_fallback(target);
            user_config = user_config_load.config;
        }
        apply_user_config_to_audio_director();
        if (sync_runtime_lang_and_weather) {
            language = user_config.language;
            level_panel.set_language(language);
            highlights.set_language(language);
            weather_physics_enabled = user_config.weather_physics_opt_in;
        }
        return user_config_load.loaded_from_disk;
    }

    void load_audio_director_mod_from_dir(const std::filesystem::path& pack_dir) {
        has_audio_mod = false;
        audio_director.clear_mod_config();
        apply_user_config_to_audio_director();
        if (pack_dir.empty()) {
            return;
        }
        std::error_code ec;
        for (const char* name : {"audio_director.json", "audio_director_mod.json", "audio_overrides.json"}) {
            const auto path = pack_dir / name;
            if (!std::filesystem::is_regular_file(path, ec)) {
                continue;
            }
            std::ifstream in(path, std::ios::binary);
            if (!in) {
                continue;
            }
            const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            auto parsed = std::make_unique<ClassicAudioDirectorModConfig>();
            if (parse_classic_audio_director_mod_json(raw, *parsed)) {
                audio_director.apply_mod_config(*parsed);
                apply_user_config_to_audio_director();
                has_audio_mod = true;
                return;
            }
        }
    }

    void load_anim_timeline_mod_from_dir(const std::filesystem::path& pack_dir) {
        has_anim_mod = false;
        if (!pack_dir.empty()) {
            std::error_code ec;
            for (const char* name : {"anim_timeline.json", "anim_timelines.json", "animation_timeline.json"}) {
                const auto path = pack_dir / name;
                if (!std::filesystem::is_regular_file(path, ec)) {
                    continue;
                }
                std::ifstream in(path, std::ios::binary);
                if (!in) {
                    continue;
                }
                const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                auto parsed = std::make_unique<ClassicAnimTimelineModPack>();
                if (parse_classic_anim_timeline_mod_json(raw, *parsed) &&
                    anim_player.load_mod_pack(*parsed)) {
                    has_anim_mod = true;
                    anim_was_duel_mode = false;
                    (void)anim_player.play_clip_by_index(0u);
                    return;
                }
            }
        }
        (void)anim_player.load_minimal_synthetic_pack();
        anim_was_duel_mode = false;
        (void)anim_player.play_clip_by_index(0u);
    }

    void trigger_audio_cue(MatchAudioEventKind ev) noexcept {
        const auto st = audio_director.trigger_event(ev);
        if (st == AudioTriggerStatus::triggered ||
            st == AudioTriggerStatus::stole_lower_priority_slot) {
            ++audio_events_routed;
        }
    }

    void step_audio_from_transition(
        const MatchRuntimeState& prev_state,
        const MatchRuntimeState& next_state,
        const ClassicMatchStats& prev_stats,
        const ClassicMatchStats& next_stats,
        const ClassicMatchFlowState& prev_flow,
        const ClassicMatchFlowState& next_flow,
        std::uint32_t elapsed_ms) noexcept {
        const auto prev_phase = prev_state.session.phase;
        const auto next_phase = next_state.session.phase;

        const bool is_goal_score =
            next_state.session.score &&
            ((prev_state.session.score &&
              (next_state.session.score->left_goals > prev_state.session.score->left_goals ||
               next_state.session.score->right_goals > prev_state.session.score->right_goals)) ||
             (!prev_state.session.score &&
              (next_state.session.score->left_goals > 0u ||
               next_state.session.score->right_goals > 0u)));
        const bool is_goal =
            (next_phase == FieldSessionPhase::goal_celebration_pending &&
             prev_phase != FieldSessionPhase::goal_celebration_pending) ||
            is_goal_score ||
            (next_flow.home_goals > prev_flow.home_goals ||
             next_flow.away_goals > prev_flow.away_goals) ||
            (next_stats.teams[0].goals > prev_stats.teams[0].goals ||
             next_stats.teams[1].goals > prev_stats.teams[1].goals);

        const bool is_full_time =
            (next_phase == FieldSessionPhase::match_result_pending &&
             prev_phase != FieldSessionPhase::match_result_pending) ||
            (prev_flow.stage != ClassicMatchFlowStage::finished &&
             next_flow.stage == ClassicMatchFlowStage::finished);

        const bool prev_obs_interval =
            (prev_phase >= FieldSessionPhase::observed_period_display &&
             prev_phase <= FieldSessionPhase::observed_interval_restart);
        const bool next_obs_interval =
            (next_phase >= FieldSessionPhase::observed_period_display &&
             next_phase <= FieldSessionPhase::observed_interval_restart);
        const bool is_halftime =
            (next_phase == FieldSessionPhase::period_end &&
             prev_phase != FieldSessionPhase::period_end) ||
            (prev_flow.stage == ClassicMatchFlowStage::playing &&
             next_flow.stage == ClassicMatchFlowStage::interval) ||
            (next_obs_interval && !prev_obs_interval);

        const bool is_kickoff =
            (next_phase == FieldSessionPhase::goal_kickoff_pending &&
             prev_phase != FieldSessionPhase::goal_kickoff_pending) ||
            (next_phase == FieldSessionPhase::restart_action_poll &&
             prev_phase != FieldSessionPhase::restart_action_poll) ||
            (prev_flow.stage == ClassicMatchFlowStage::interval &&
             next_flow.stage == ClassicMatchFlowStage::playing);

        const bool is_pass =
            (next_state.pass_stage != MatchPassStage::none &&
             prev_state.pass_stage == MatchPassStage::none) ||
            (next_state.pass_stage == MatchPassStage::handoff &&
             prev_state.pass_stage != MatchPassStage::handoff) ||
            (next_stats.teams[0].passes_attempted > prev_stats.teams[0].passes_attempted ||
             next_stats.teams[1].passes_attempted > prev_stats.teams[1].passes_attempted);

        const bool is_shot =
            (next_state.session.shot_flight.has_value() &&
             !prev_state.session.shot_flight.has_value()) ||
            (next_phase == FieldSessionPhase::shot_flight_pending &&
             prev_phase != FieldSessionPhase::shot_flight_pending) ||
            (next_stats.teams[0].shots > prev_stats.teams[0].shots ||
             next_stats.teams[1].shots > prev_stats.teams[1].shots);

        const bool is_special =
            (next_state.session.special_move_context.has_value() &&
             !prev_state.session.special_move_context.has_value()) ||
            (next_stats.teams[0].special_moves > prev_stats.teams[0].special_moves ||
             next_stats.teams[1].special_moves > prev_stats.teams[1].special_moves);

        const bool is_keeper_save =
            (next_phase == FieldSessionPhase::keeper_possession &&
             prev_phase != FieldSessionPhase::keeper_possession) ||
            (next_phase == FieldSessionPhase::direct_keeper_possession &&
             prev_phase != FieldSessionPhase::direct_keeper_possession) ||
            (next_stats.teams[0].keeper_saves > prev_stats.teams[0].keeper_saves ||
             next_stats.teams[1].keeper_saves > prev_stats.teams[1].keeper_saves);

        const bool is_keeper_punch =
            (next_phase == FieldSessionPhase::keeper_punch_recovery &&
             prev_phase != FieldSessionPhase::keeper_punch_recovery);

        const bool is_post_hit =
            (next_phase == FieldSessionPhase::stunned_keeper_pending &&
             prev_phase != FieldSessionPhase::stunned_keeper_pending);

        const bool is_tackle =
            (next_stats.teams[0].interceptions > prev_stats.teams[0].interceptions ||
             next_stats.teams[1].interceptions > prev_stats.teams[1].interceptions) ||
            ((next_phase == FieldSessionPhase::field_contact_compared ||
              next_phase == FieldSessionPhase::restart_contact_compared) &&
             prev_phase != next_phase);

        const bool is_block =
            (next_phase == FieldSessionPhase::area_pass_blocked_positioned &&
             prev_phase != FieldSessionPhase::area_pass_blocked_positioned) ||
            (next_phase == FieldSessionPhase::ordinary_return_shot_blocked_positioned &&
             prev_phase != FieldSessionPhase::ordinary_return_shot_blocked_positioned);

        const bool entered_keeper_duel =
            ClassicDuelActionOverlay::is_keeper_duel_phase(next_phase) &&
            !ClassicDuelActionOverlay::is_keeper_duel_phase(prev_phase);

        if (is_kickoff) trigger_audio_cue(MatchAudioEventKind::kickoff_whistle);
        if (is_halftime) trigger_audio_cue(MatchAudioEventKind::halftime_whistle);
        if (is_full_time) trigger_audio_cue(MatchAudioEventKind::full_time_whistle);
        if (is_pass) trigger_audio_cue(MatchAudioEventKind::pass_kick);
        if (is_shot) trigger_audio_cue(MatchAudioEventKind::shot_kick);
        if (is_special) trigger_audio_cue(MatchAudioEventKind::special_shot_sting);
        if (is_tackle) trigger_audio_cue(MatchAudioEventKind::tackle_impact);
        if (is_block) trigger_audio_cue(MatchAudioEventKind::block_deflect);
        if (is_keeper_save) trigger_audio_cue(MatchAudioEventKind::keeper_save);
        if (is_keeper_punch) trigger_audio_cue(MatchAudioEventKind::keeper_punch);
        if (is_post_hit) trigger_audio_cue(MatchAudioEventKind::post_hit);
        if (is_goal) {
            trigger_audio_cue(MatchAudioEventKind::goal_roar);
            trigger_audio_cue(MatchAudioEventKind::crowd_swell);
        } else if (entered_keeper_duel) {
            trigger_audio_cue(MatchAudioEventKind::crowd_swell);
        }

        audio_director.sync_weather_ambience(weather_sample);
        if (elapsed_ms > 0u) {
            audio_director.tick(elapsed_ms);
        }
    }

    void step_anim_from_state(const MatchRuntimeState* state, std::uint32_t delta_ticks) noexcept {
        if (!anim_player.is_loaded()) {
            (void)anim_player.load_minimal_synthetic_pack();
        }
        if (state != nullptr) {
            const bool in_duel = ClassicDuelActionOverlay::is_duel_or_action_phase(state->session);
            const bool facing_left = (state->session.current.field.side != 0u);
            anim_player.set_primary_facing_flip_x(facing_left);
            anim_player.set_secondary_facing_flip_x(!facing_left);
            const std::int32_t spin_speed =
                (state->session.shot_flight.has_value() || state->pass_stage != MatchPassStage::none)
                    ? 8192
                    : kClassicAnimTimelineQ12Unity;
            anim_player.set_ball_spin_speed_q12(spin_speed);
            if (in_duel) {
                if (!anim_was_duel_mode || !anim_player.sample_pose().timeline_mode) {
                    if (!anim_player.play_timeline("synthetic_duel_cutin")) {
                        (void)anim_player.play_timeline_by_index(0u);
                    }
                }
                anim_was_duel_mode = true;
            } else {
                if (anim_was_duel_mode || anim_player.sample_pose().timeline_mode ||
                    !anim_player.sample_pose().active) {
                    if (!anim_player.play_clip("synthetic_stride")) {
                        (void)anim_player.play_clip_by_index(0u);
                    }
                }
                anim_was_duel_mode = false;
            }
        }
        if (delta_ticks > 0u) {
            anim_player.advance(delta_ticks);
            anim_ticks_advanced += delta_ticks;
        }
    }

    void save_achievements_if_configured() const {
        if (!save_dir) {
            return;
        }
        std::error_code ec;
        std::filesystem::create_directories(*save_dir, ec);
        (void)achievements.save_with_crc_sidecar(*save_dir / "achievements.cmjachv");
    }

    void save_tutorial_if_configured() const {
        if (!save_dir) {
            return;
        }
        std::error_code ec;
        std::filesystem::create_directories(*save_dir, ec);
        const auto target = *save_dir / "tutorial_state.json";
        const auto tmp = *save_dir / "tutorial_state.json.tmp";
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            return;
        }
        const std::string payload = serialize_classic_tutorial_state_json(tutorial);
        out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        out.close();
        if (!out) {
            std::filesystem::remove(tmp, ec);
            return;
        }
        std::filesystem::rename(tmp, target, ec);
        if (ec) {
            std::filesystem::remove(tmp, ec);
        }
    }

    void update_level_panel_from_state(const MatchRuntimeState& state, ClassicLanguage lang) {
        language = lang;
        level_panel.set_language(lang);
        const auto& field = state.session.current.field;
        const std::uint8_t slot = field.ball_owner < 22u
            ? field.ball_owner
            : (field.side == 0u ? std::uint8_t{10u} : std::uint8_t{20u});
        const auto& p = field.roster[slot];
        const bool is_gk = (slot == 0u || slot == 11u);
        const std::uint8_t jersey = static_cast<std::uint8_t>((slot % 11u) + 1u);
        const std::uint8_t ptype = p.type > 0u ? p.type : std::uint8_t{1u};
        const std::uint8_t lv_after = p.level > 0u ? p.level : std::uint8_t{1u};
        const std::uint16_t xp_after = (state.session.experience && slot < 11u)
            ? state.session.experience->totals[slot]
            : 0u;
        const std::uint16_t award_delta = (state.session.campaign && state.session.campaign->last_result)
            ? state.session.campaign->last_result->awarded_base.value_or(0u)
            : 0u;
        const std::uint16_t xp_before = (xp_after > award_delta)
            ? static_cast<std::uint16_t>(xp_after - award_delta)
            : 0u;
        bool leveled_in_last = false;
        if (state.session.campaign && state.session.campaign->last_result && lv_after > 1u) {
            for (const auto ct : state.session.campaign->last_result->changed_types) {
                if (ct == ptype) {
                    leveled_in_last = true;
                    break;
                }
            }
        }
        const std::uint8_t lv_before = leveled_in_last
            ? static_cast<std::uint8_t>(lv_after - 1u)
            : lv_after;

        (void)level_panel.update_from_classic_campaign(
            ptype, jersey, is_gk, lv_before, xp_before, xp_after, level_curve);
    }
};

ClassicHostSpRuntime::ClassicHostSpRuntime() : impl_(std::make_unique<Impl>()) {}
ClassicHostSpRuntime::~ClassicHostSpRuntime() = default;
ClassicHostSpRuntime::ClassicHostSpRuntime(ClassicHostSpRuntime&&) noexcept = default;
ClassicHostSpRuntime& ClassicHostSpRuntime::operator=(ClassicHostSpRuntime&&) noexcept = default;

void ClassicHostSpRuntime::initialize(
    const std::optional<std::filesystem::path>& save_dir,
    const std::filesystem::path& workspace_root,
    ClassicLanguage lang,
    agy::DifficultyProfileId diff) {
    impl_->initialized = true;
    impl_->save_dir = save_dir;
    impl_->language = lang;
    impl_->difficulty = diff;
    impl_->level_panel.set_language(lang);
    impl_->highlights.reset(90u, 60u);
    impl_->highlights.set_language(lang);
    impl_->mod_browser.load_builtin_catalog();
    impl_->mod_browser.scan_workspace_packs(workspace_root);

    impl_->audio_director.reset();
    impl_->audio_events_routed = 0u;
    (void)impl_->load_user_config_internal(std::nullopt, false);
    impl_->weather_physics_enabled = impl_->user_config.weather_physics_opt_in;
    (void)impl_->anim_player.load_minimal_synthetic_pack();
    impl_->anim_was_duel_mode = false;
    impl_->anim_ticks_advanced = 0u;
    (void)impl_->anim_player.play_clip_by_index(0u);

    if (save_dir) {
        std::error_code ec;
        const auto achv_path = *save_dir / "achievements.cmjachv";
        if (std::filesystem::exists(achv_path, ec)) {
            (void)impl_->achievements.load_with_crc_sidecar(achv_path, true);
        }
        const auto tut_path = *save_dir / "tutorial_state.json";
        if (std::filesystem::exists(tut_path, ec)) {
            std::ifstream in(tut_path, std::ios::binary);
            if (in) {
                std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                ClassicTutorialState loaded{};
                if (parse_classic_tutorial_state_json(raw, loaded) == ClassicTutorialError::ok) {
                    // Keep Classic optional tutorial OFF at startup unless user toggles it on.
                    loaded.enabled = false;
                    impl_->tutorial = loaded;
                }
            }
        }
    }
}

void ClassicHostSpRuntime::set_language(ClassicLanguage lang) {
    impl_->language = lang;
    impl_->level_panel.set_language(lang);
    impl_->highlights.set_language(lang);
}

void ClassicHostSpRuntime::set_difficulty(agy::DifficultyProfileId diff) {
    impl_->difficulty = diff;
}

void ClassicHostSpRuntime::set_active_mod_pack(
    std::string_view pack_id,
    const std::filesystem::path& pack_dir) {
    const std::string dir_str = pack_dir.u8string();
    impl_->asian_cup_active =
        contains_case_insensitive(pack_id, "asia-cup") ||
        contains_case_insensitive(dir_str, "asia-cup");
    if (!pack_id.empty()) {
        (void)impl_->mod_browser.select_by_id(pack_id);
        (void)impl_->mod_browser.set_pack_enabled(pack_id, true);
    }
    if (!pack_dir.empty()) {
        std::error_code ec;
        for (const char* tut_name : {"tutorial_overrides.json", "tutorial_state.json"}) {
            const auto p = pack_dir / tut_name;
            if (std::filesystem::is_regular_file(p, ec)) {
                std::ifstream in(p, std::ios::binary);
                if (in) {
                    std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                    ClassicTutorialState override_tut{};
                    if (parse_classic_tutorial_state_json(raw, override_tut) == ClassicTutorialError::ok) {
                        override_tut.enabled = impl_->tutorial.enabled;
                        impl_->tutorial = override_tut;
                        break;
                    }
                }
            }
        }
        const auto achv_bin = pack_dir / "achievements.cmjachv";
        if (std::filesystem::is_regular_file(achv_bin, ec)) {
            ClassicAchievementTracker override_ach{};
            if (override_ach.load_with_crc_sidecar(achv_bin, true) == ClassicAchievementsError::ok) {
                impl_->achievements = std::move(override_ach);
            }
        } else {
            for (const char* ach_name : {"achievements_overrides.json", "achievements.json"}) {
                const auto p = pack_dir / ach_name;
                if (std::filesystem::is_regular_file(p, ec)) {
                    std::ifstream in(p, std::ios::binary);
                    if (in) {
                        std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                        ClassicAchievementTracker override_ach{};
                        if (ClassicAchievementTracker::parse_json(raw, override_ach) == ClassicAchievementsError::ok) {
                            impl_->achievements = std::move(override_ach);
                            break;
                        }
                    }
                }
            }
        }
        impl_->has_weather_mod = false;
        impl_->weather_mod_config = ClassicWeatherModPackConfig{};
        for (const char* wname : {"weather_overrides.json", "weather_mod.json", "weather.json"}) {
            const auto wp = pack_dir / wname;
            if (std::filesystem::is_regular_file(wp, ec)) {
                std::ifstream win(wp, std::ios::binary);
                if (win) {
                    std::string raw((std::istreambuf_iterator<char>(win)), std::istreambuf_iterator<char>());
                    ClassicWeatherModPackConfig parsed_w{};
                    if (parse_classic_weather_mod_json(raw, parsed_w)) {
                        impl_->weather_mod_config = std::move(parsed_w);
                        impl_->has_weather_mod = true;
                        break;
                    }
                }
            }
        }
    }
    impl_->load_audio_director_mod_from_dir(pack_dir);
    impl_->load_anim_timeline_mod_from_dir(pack_dir);
}

void ClassicHostSpRuntime::on_match_started(const MatchRuntimeState& state, ClassicLanguage lang) {
    impl_->highlights.reset(90u, 60u);
    impl_->highlights.set_language(lang);
    impl_->trailed_before_winning = false;
    impl_->post_match_evaluated = false;
    impl_->update_level_panel_from_state(state, lang);
    std::uint8_t stg1 = 1u;
    if (state.session.experience && state.session.experience->opponent_stage < 34u) {
        stg1 = static_cast<std::uint8_t>(state.session.experience->opponent_stage + 1u);
    }
    impl_->weather_forecast = build_classic_match_weather_forecast(
        stg1,
        0u,
        WeatherPresetOverride::none,
        impl_->has_weather_mod ? &impl_->weather_mod_config : nullptr);
    const std::uint8_t p27 = (state.session.lifecycle && state.session.lifecycle->period27)
        ? *state.session.lifecycle->period27
        : 0u;
    const ClassicMatchPeriod per = p27 <= 3u
        ? static_cast<ClassicMatchPeriod>(p27)
        : ClassicMatchPeriod::first_half;
    impl_->weather_sample = evaluate_weather_cycle(
        impl_->weather_forecast,
        to_weather_cycle_period(per),
        0.0f);
    impl_->audio_director.sync_weather_ambience(impl_->weather_sample);
    impl_->step_anim_from_state(&state, 0u);
}

void ClassicHostSpRuntime::observe_live_tick(
    const MatchRuntimeState& prev_state,
    const MatchRuntimeState& next_state,
    const ClassicMatchStats& prev_stats,
    const ClassicMatchStats& next_stats,
    const ClassicMatchFlowState& prev_flow,
    const ClassicMatchFlowState& next_flow,
    const ClassicBenchState& prev_bench,
    const ClassicBenchState& next_bench,
    ClassicLanguage lang,
    std::uint32_t frame_index,
    bool& out_tutorial_completed_step,
    bool& out_achievement_unlocked) {
    out_tutorial_completed_step = false;
    out_achievement_unlocked = false;

    impl_->language = lang;
    impl_->highlights.observe_tick(&prev_state, next_state, frame_index);
    impl_->update_level_panel_from_state(next_state, lang);
    impl_->step_audio_from_transition(
        prev_state, next_state, prev_stats, next_stats, prev_flow, next_flow, 16u);
    impl_->step_anim_from_state(&next_state, 1u);

    const std::uint8_t hg = next_state.session.score ? next_state.session.score->left_goals : 0u;
    const std::uint8_t ag = next_state.session.score ? next_state.session.score->right_goals : 0u;
    if (ag > hg) {
        impl_->trailed_before_winning = true;
    }

    if (impl_->tutorial.enabled && !impl_->tutorial.paused) {
        if (observe_classic_tutorial_match_step(
                impl_->tutorial,
                prev_state, next_state,
                &prev_stats, &next_stats,
                &prev_flow, &next_flow,
                &prev_bench, &next_bench)) {
            out_tutorial_completed_step = true;
            impl_->tutorial_toast_ttl_frames = Impl::kToastDurationFrames;
            if (impl_->tutorial.all_completed()) {
                const auto now_sec = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::seconds>(
                        std::chrono::system_clock::now().time_since_epoch()).count());
                if (impl_->achievements.record_progress(
                        ClassicAchievementId::tutorial_graduate, 1u, now_sec)) {
                    out_achievement_unlocked = true;
                    impl_->achievement_toast_ttl_frames = Impl::kToastDurationFrames;
                    impl_->save_achievements_if_configured();
                }
            }
            impl_->save_tutorial_if_configured();
        }
    }
}

void ClassicHostSpRuntime::observe_post_match(
    const MatchRuntimeState& state,
    const ClassicMatchFlowState& flow,
    const ClassicMatchStats& stats,
    const ClassicBenchState* bench,
    ClassicLanguage lang,
    bool& out_achievement_unlocked) {
    out_achievement_unlocked = false;
    impl_->language = lang;
    impl_->update_level_panel_from_state(state, lang);

    const bool finished = (flow.stage == ClassicMatchFlowStage::finished ||
                           state.session.phase == FieldSessionPhase::match_result_pending);
    if (!finished || impl_->post_match_evaluated) {
        return;
    }
    impl_->post_match_evaluated = true;

    ClassicCampaignState camp{};
    if (state.session.lifecycle) {
        camp.current_stage = flow.original.stage < 34u ? flow.original.stage : 0u;
        camp.completed = (state.session.lifecycle->stage == ClassicMatchLifecycleStage::ending);
    } else if (flow.original.stage < 34u) {
        camp.current_stage = flow.original.stage;
    }
    const bool hard_diff = (impl_->difficulty == agy::DifficultyProfileId::hard);
    const bool won_match = flow.summary
        ? (flow.summary->outcome == ClassicMatchOutcome::home_win)
        : (flow.home_goals > flow.away_goals);
    const bool asia_final = impl_->asian_cup_active && won_match && camp.current_stage >= 20u;
    const auto now_sec = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());

    const auto snap = build_achievement_snapshot_from_match(
        flow, stats, bench, &camp, &impl_->tutorial,
        impl_->trailed_before_winning, hard_diff,
        impl_->asian_cup_active, asia_final, now_sec);
    const auto unlocked = impl_->achievements.evaluate_snapshot(snap);
    if (!unlocked.empty()) {
        out_achievement_unlocked = true;
        impl_->achievement_toast_ttl_frames = Impl::kToastDurationFrames;
        impl_->save_achievements_if_configured();
    }
}

void ClassicHostSpRuntime::tick_toasts() {
    if (impl_->tutorial_toast_ttl_frames > 0u) {
        --impl_->tutorial_toast_ttl_frames;
        if (impl_->tutorial_toast_ttl_frames == 0u) {
            clear_classic_tutorial_toast(impl_->tutorial);
        }
    }
    if (impl_->achievement_toast_ttl_frames > 0u) {
        --impl_->achievement_toast_ttl_frames;
        if (impl_->achievement_toast_ttl_frames == 0u) {
            (void)impl_->achievements.dismiss_toast();
            if (impl_->achievements.pending_toast_count() > 0u) {
                impl_->achievement_toast_ttl_frames = Impl::kToastDurationFrames;
            }
        }
    }
}

void ClassicHostSpRuntime::toggle_level_panel() {
    impl_->level_panel_pinned = !impl_->level_panel_pinned;
}

void ClassicHostSpRuntime::set_level_panel_pinned(bool pinned) {
    impl_->level_panel_pinned = pinned;
}

bool ClassicHostSpRuntime::level_panel_pinned() const noexcept {
    return impl_->level_panel_pinned;
}

ClassicSpLevelPanelHostView ClassicHostSpRuntime::build_level_panel_view(
    const MatchRuntimeState& state,
    ClassicLanguage lang,
    bool force_visible) const {
    ClassicSpLevelPanelHostView out{};
    if (!force_visible && !impl_->level_panel_pinned) {
        return out;
    }
    impl_->update_level_panel_from_state(state, lang);
    const auto pv = impl_->level_panel.current_view();
    if (!pv.visible) {
        return out;
    }
    const bool rtl = pv.right_to_left;
    out.active = true;
    out.right_to_left = rtl;
    out.leveled_up = pv.leveled_up;
    out.is_max_level = pv.is_max_level;
    out.xp_progress_permille = pv.xp_progress_permille;
    out.title = classic_story_utf8_to_wide(pv.panel_title);
    out.player_line = classic_story_utf8_to_wide(pv.player_name) + L"  " +
        classic_ltr(L"#" + std::to_wstring(pv.jersey_number), rtl);
    if (pv.leveled_up) {
        out.level_badge = classic_story_utf8_to_wide(pv.level_label) + L" " +
            sp_ltr_num(pv.level_before, rtl) + L"\u2192" + sp_ltr_num(pv.level_after, rtl);
    } else {
        out.level_badge = classic_story_utf8_to_wide(pv.level_label) + L" " +
            sp_ltr_num(pv.level_after, rtl);
    }
    out.xp_line = classic_story_utf8_to_wide(pv.xp_label) + L" " + sp_ltr_num(pv.xp_total, rtl);
    out.next_level_line = pv.is_max_level
        ? classic_story_utf8_to_wide(pv.max_level_label)
        : (classic_story_utf8_to_wide(pv.next_level_label) + L" " + sp_ltr_num(pv.xp_to_next_level, rtl));

    const std::size_t row_cap = std::min<std::size_t>(pv.stat_row_count, 4u);
    out.rows.reserve(row_cap);
    for (std::size_t i = 0u; i < row_cap; ++i) {
        const auto& r = pv.stat_rows[i];
        ClassicSpLevelStatHostRow hr{};
        hr.label = classic_story_utf8_to_wide(r.label);
        hr.delta = r.delta;
        hr.highlighted = r.highlighted;
        std::wstring val = std::to_wstring(r.after_value);
        if (r.delta > 0) {
            val += L" (+" + std::to_wstring(r.delta) + L")";
        }
        hr.value_text = classic_ltr(val, rtl);
        out.rows.push_back(std::move(hr));
    }
    return out;
}

bool ClassicHostSpRuntime::trigger_or_cycle_highlights(
    std::uint32_t total_frames,
    ClassicLanguage lang,
    std::uint32_t& out_target_frame) {
    impl_->highlights.set_language(lang);
    if (impl_->highlights.bookmark_count() == 0u) {
        return false;
    }
    if (!impl_->highlights.is_playback_active()) {
        if (!impl_->highlights.trigger_instant_playback(total_frames, lang)) {
            return false;
        }
    } else {
        (void)impl_->highlights.next_highlight();
    }
    out_target_frame = impl_->highlights.current_frame();
    return true;
}

void ClassicHostSpRuntime::stop_highlight_playback() {
    impl_->highlights.stop_playback();
}

ClassicSpHighlightBannerHostView ClassicHostSpRuntime::build_highlight_banner_view(
    ClassicLanguage lang) const {
    ClassicSpHighlightBannerHostView out{};
    const std::size_t count = impl_->highlights.bookmark_count();
    out.has_bookmarks = (count > 0u);
    out.playback_active = impl_->highlights.is_playback_active();
    out.right_to_left = is_classic_rtl(lang);
    out.bookmark_count = count;
    if (!out.has_bookmarks) {
        return out;
    }
    out.bookmark_index = impl_->highlights.current_bookmark_index();
    out.target_frame = impl_->highlights.current_frame();
    const std::wstring count_str = classic_ltr(std::to_wstring(count), out.right_to_left);
    out.badge_text = sp_pick_wide(
        lang,
        L"[H] Highlights (",
        L"[\u202AH\u202C] \u0623\u0628\u0631\u0632 \u0627\u0644\u0644\u0642\u0637\u0627\u062A (",
        L"[H] \u30CF\u30A4\u30E9\u30A4\u30C8 (") + count_str + L")";

    if (const auto* bm = impl_->highlights.bookmark_at(out.bookmark_index)) {
        const std::wstring idx_str = classic_ltr(
            std::to_wstring(out.bookmark_index + 1u) + L"/" + std::to_wstring(count),
            out.right_to_left);
        out.detail_text = sp_highlight_kind_label(bm->kind, lang) + L" \u00B7 " + idx_str;
    }
    return out;
}

void ClassicHostSpRuntime::toggle_tutorial() {
    if (!impl_->tutorial.enabled) {
        if (impl_->tutorial.all_resolved()) {
            reset_classic_tutorial(impl_->tutorial);
        }
        start_classic_tutorial(impl_->tutorial, impl_->tutorial.active_lesson);
    } else {
        impl_->tutorial.enabled = false;
        pause_classic_tutorial(impl_->tutorial);
    }
    impl_->save_tutorial_if_configured();
}

void ClassicHostSpRuntime::set_tutorial_enabled(bool enabled) {
    if (enabled && !impl_->tutorial.enabled) {
        start_classic_tutorial(impl_->tutorial, impl_->tutorial.active_lesson);
    } else if (!enabled) {
        impl_->tutorial.enabled = false;
    }
    impl_->save_tutorial_if_configured();
}

bool ClassicHostSpRuntime::tutorial_enabled() const noexcept {
    return impl_->tutorial.enabled;
}

bool ClassicHostSpRuntime::skip_current_tutorial_lesson() {
    if (!impl_->tutorial.enabled) {
        return false;
    }
    const bool ok = skip_current_classic_tutorial_lesson(impl_->tutorial);
    impl_->save_tutorial_if_configured();
    return ok;
}

ClassicSpTutorialHostView ClassicHostSpRuntime::build_tutorial_view(ClassicLanguage lang) const {
    ClassicSpTutorialHostView out{};
    if (!impl_->tutorial.enabled) {
        return out;
    }
    const auto tv = build_classic_tutorial_view(impl_->tutorial, lang);
    const auto& spec = classic_tutorial_lesson_spec(impl_->tutorial.active_lesson);
    const bool rtl = is_classic_rtl(lang);
    out.visible = tv.visible;
    out.paused = tv.paused;
    out.right_to_left = rtl;
    out.completed_all = tv.completed_all;
    out.completion_percent = tv.completion_percent;
    out.optional_badge = sp_pick_wide(
        lang,
        L"OPTIONAL TUTORIAL",
        L"\u062A\u062F\u0631\u064A\u0628 \u0627\u062E\u062A\u064A\u0627\u0631\u064A",
        L"\u4EFB\u610F\u30C1\u30E5\u30FC\u30C8\u30EA\u30A2\u30EB");
    out.progress_label = classic_ltr(
        std::to_wstring(tv.lesson_index + 1u) + L"/" + std::to_wstring(tv.total_lessons), rtl) +
        L" (" + classic_ltr(std::to_wstring(tv.completion_percent) + L"%", rtl) + L")";
    out.title = sp_logical_trilingual(spec.title, lang);
    out.objective = sp_logical_trilingual(spec.objective, lang);
    out.controls_hint = sp_logical_trilingual(spec.controls_hint, lang);
    out.action_hints = sp_pick_wide(
        lang,
        L"Shift+F4 Hide \u00B7 K Skip",
        L"\u202AShift+F4\u202C \u0625\u062E\u0641\u0627\u0621 \u00B7 \u202AK\u202C \u062A\u062E\u0637\u064A",
        L"Shift+F4 \u975E\u8868\u793A \u00B7 K \u30B9\u30AD\u30C3\u30D7");
    if (impl_->tutorial.last_completed_toast.has_value()) {
        const auto& done_spec = classic_tutorial_lesson_spec(*impl_->tutorial.last_completed_toast);
        out.toast_text = sp_logical_trilingual(done_spec.success_toast, lang);
    }
    return out;
}

void ClassicHostSpRuntime::toggle_achievements_gallery() {
    impl_->achievements_gallery_open = !impl_->achievements_gallery_open;
    if (impl_->achievements_gallery_open) {
        impl_->achievements_scroll_offset = 0u;
    }
}

void ClassicHostSpRuntime::close_achievements_gallery() {
    impl_->achievements_gallery_open = false;
}

bool ClassicHostSpRuntime::achievements_gallery_active() const noexcept {
    return impl_->achievements_gallery_open;
}

void ClassicHostSpRuntime::scroll_achievements_gallery(int delta) {
    constexpr std::size_t kPageRows = 5u;
    constexpr std::size_t max_off = kClassicAchievementCount > kPageRows
        ? (kClassicAchievementCount - kPageRows)
        : 0u;
    const int next = std::clamp(
        static_cast<int>(impl_->achievements_scroll_offset) + delta,
        0,
        static_cast<int>(max_off));
    impl_->achievements_scroll_offset = static_cast<std::size_t>(next);
}

ClassicSpAchievementToastHostView ClassicHostSpRuntime::build_achievement_toast_view(
    ClassicLanguage lang) const {
    ClassicSpAchievementToastHostView out{};
    if (impl_->achievements.pending_toast_count() == 0u || impl_->achievement_toast_ttl_frames == 0u) {
        return out;
    }
    const auto tv = impl_->achievements.peek_toast(lang);
    if (!tv.visible) {
        return out;
    }
    const auto& spec = classic_achievement_spec(tv.id);
    out.visible = true;
    out.right_to_left = is_classic_rtl(lang);
    out.badge_label = sp_pick_wide(
        lang,
        L"ACHIEVEMENT",
        L"\u0625\u0646\u062C\u0627\u0632 \u062C\u062F\u064A\u062F",
        L"\u5B9F\u7E3E\u89E3\u9664");
    out.title = sp_logical_trilingual(spec.title, lang);
    out.description = sp_logical_trilingual(spec.description, lang);
    return out;
}

ClassicSpAchievementGalleryHostView ClassicHostSpRuntime::build_achievements_gallery_view(
    ClassicLanguage lang) const {
    ClassicSpAchievementGalleryHostView out{};
    if (!impl_->achievements_gallery_open) {
        return out;
    }
    const bool rtl = is_classic_rtl(lang);
    constexpr std::size_t kPageRows = 5u;
    constexpr std::size_t kMaxOff = kClassicAchievementCount > kPageRows
        ? (kClassicAchievementCount - kPageRows)
        : 0u;
    out.active = true;
    out.right_to_left = rtl;
    out.scroll_offset = impl_->achievements_scroll_offset;
    out.max_scroll_offset = kMaxOff;
    out.unlocked_count = impl_->achievements.unlocked_count();
    out.total_count = kClassicAchievementCount;
    out.header_title = sp_pick_wide(
        lang,
        L"SINGLE-PLAYER ACHIEVEMENTS",
        L"\u0625\u0646\u062C\u0627\u0632\u0627\u062A \u0627\u0644\u0644\u0639\u0628 \u0627\u0644\u0641\u0631\u062F\u064A",
        L"\u30B7\u30F3\u30B0\u30EB\u30D7\u30EC\u30A4\u5B9F\u7E3E");
    out.summary_line = classic_ltr(
        std::to_wstring(out.unlocked_count) + L"/" + std::to_wstring(out.total_count) +
        L" (" + std::to_wstring(impl_->achievements.completion_percent()) + L"%)", rtl);
    out.controls_hint = sp_pick_wide(
        lang,
        L"\u2191/\u2193 Scroll \u00B7 Y/Esc/Back Close",
        L"\u2191/\u2193 \u062A\u0645\u0631\u064A\u0631 \u00B7 \u202AY/Esc\u202C \u0625\u063A\u0644\u0627\u0642",
        L"\u2191/\u2193 \u30B9\u30AF\u30ED\u30FC\u30EB \u00B7 Y/Esc \u9589\u3058\u308B");
    out.items.reserve(kClassicAchievementCount);
    for (std::size_t i = 0u; i < kClassicAchievementCount; ++i) {
        const auto id = static_cast<ClassicAchievementId>(i);
        const auto& spec = classic_achievement_spec(id);
        const auto& ent = impl_->achievements.entry(id);
        ClassicSpAchievementGalleryHostItem item{};
        item.unlocked = ent.unlocked;
        item.title = sp_logical_trilingual(spec.title, lang);
        item.description = sp_logical_trilingual(spec.description, lang);
        item.status_badge = ent.unlocked
            ? sp_pick_wide(lang, L"UNLOCKED", L"\u0645\u0641\u062A\u0648\u062D", L"\u89E3\u9664\u6E08")
            : sp_pick_wide(lang, L"LOCKED", L"\u0645\u063A\u0644\u0642", L"\u672A\u89E3\u9664");
        item.progress_text = classic_ltr(
            std::to_wstring(ent.progress_value) + L"/" + std::to_wstring(ent.target_value), rtl);
        out.items.push_back(std::move(item));
    }
    return out;
}

ClassicSpModPackHostBadge ClassicHostSpRuntime::describe_mod_pack(
    std::string_view pack_id,
    std::string_view folder_name,
    ClassicLanguage lang) const {
    ClassicSpModPackHostBadge out{};
    out.right_to_left = is_classic_rtl(lang);
    const bool is_asia =
        contains_case_insensitive(pack_id, "asia-cup") ||
        contains_case_insensitive(folder_name, "asia-cup");
    if (const auto* item = impl_->mod_browser.find_pack(pack_id)) {
        out.is_expansion = item->is_expansion || is_asia;
        out.description = sp_logical_trilingual(item->description, lang);
        if (item->kind == ClassicSpPackKind::story_expansion) {
            out.badge_label = sp_pick_wide(lang, L"ASIAN CUP", L"\u0643\u0623\u0633 \u0622\u0633\u064A\u0627", L"\u30A2\u30B8\u30A2\u676F");
        } else if (item->kind == ClassicSpPackKind::showcase_kit) {
            out.badge_label = sp_pick_wide(lang, L"SHOWCASE", L"\u0627\u0633\u062A\u0639\u0631\u0627\u0636", L"\u30B7\u30E7\u30FC");
        } else {
            out.badge_label = sp_pick_wide(lang, L"MOD KIT", L"\u062D\u0632\u0645\u0629 \u062A\u0639\u062F\u064A\u0644", L"MOD");
        }
        return out;
    }
    if (is_asia) {
        out.is_expansion = true;
        out.badge_label = sp_pick_wide(lang, L"ASIAN CUP", L"\u0643\u0623\u0633 \u0622\u0633\u064A\u0627", L"\u30A2\u30B8\u30A2\u676F");
    }
    return out;
}

std::wstring ClassicHostSpRuntime::build_mod_browser_sp_subtitle(ClassicLanguage lang) const {
    const auto view = impl_->mod_browser.build_view(lang);
    const std::wstring cnt = classic_ltr(std::to_wstring(view.total_count), is_classic_rtl(lang));
    return sp_pick_wide(
        lang,
        L"Single-Player Packs & Asian Cup Expansion (",
        L"\u062D\u0632\u0645 \u0627\u0644\u0644\u0639\u0628 \u0627\u0644\u0641\u0631\u062F\u064A \u0648\u062A\u0648\u0633\u0639\u0629 \u0643\u0623\u0633 \u0622\u0633\u064A\u0627 (",
        L"\u30B7\u30F3\u30B0\u30EBMOD\u30FB\u30A2\u30B8\u30A2\u30AB\u30C3\u30D7\u62E1\u5F35 (") + cnt + L")";
}

void ClassicHostSpRuntime::nav_enter_settings(bool from_pause) {
    impl_->back_nav.reset(from_pause ? ClassicSpNavScreen::pause_menu : ClassicSpNavScreen::title);
    (void)impl_->back_nav.dispatch(ClassicSpNavCommand::open_settings);
}

void ClassicHostSpRuntime::nav_enter_mods(bool from_pause) {
    impl_->back_nav.reset(from_pause ? ClassicSpNavScreen::pause_menu : ClassicSpNavScreen::title);
    (void)impl_->back_nav.dispatch(ClassicSpNavCommand::open_mod_browser);
}

void ClassicHostSpRuntime::nav_apply_settings() {
    (void)impl_->back_nav.dispatch(ClassicSpNavCommand::apply_settings);
}

void ClassicHostSpRuntime::nav_apply_mods() {
    (void)impl_->back_nav.dispatch(ClassicSpNavCommand::apply_mods);
}

bool ClassicHostSpRuntime::nav_back(bool& out_return_to_pause) {
    const auto res = impl_->back_nav.dispatch(ClassicSpNavCommand::back);
    out_return_to_pause = (res.screen == ClassicSpNavScreen::pause_menu);
    return res.back_progressed || res.screen == ClassicSpNavScreen::title || out_return_to_pause;
}

void ClassicHostSpRuntime::nav_reset_to_title() {
    impl_->back_nav.reset(ClassicSpNavScreen::title);
}

void ClassicHostSpRuntime::nav_sync_match_play() {
    impl_->back_nav.reset(ClassicSpNavScreen::match_play);
}

std::wstring ClassicHostSpRuntime::nav_back_hint(ClassicLanguage lang) const {
    return sp_pick_wide(
        lang,
        L"Esc/Back/X Back \u00B7 Del Clear Mod",
        L"\u202AEsc/Back/X\u202C \u0631\u062C\u0648\u0639 \u00B7 \u202ADel\u202C \u0625\u0644\u063A\u0627\u0621",
        L"Esc/Back/X \u623B\u308B \u00B7 Del \u89E3\u9664");
}

void ClassicHostSpRuntime::set_weather_physics_enabled(bool enabled) {
    impl_->weather_physics_enabled = enabled;
}

bool ClassicHostSpRuntime::weather_physics_enabled() const noexcept {
    return impl_->weather_physics_enabled;
}

void ClassicHostSpRuntime::sync_weather_cycle(
    const MatchRuntimeState& state,
    ClassicLanguage lang,
    PresentationEcsWorld* ecs,
    bool allow_rebirth_fx,
    bool suppress_ecs_mutation) {
    impl_->language = lang;
    const std::uint8_t p27 = (state.session.lifecycle && state.session.lifecycle->period27)
        ? *state.session.lifecycle->period27
        : 0u;
    const ClassicMatchPeriod per = p27 <= 3u
        ? static_cast<ClassicMatchPeriod>(p27)
        : ClassicMatchPeriod::first_half;
    const float rem = static_cast<float>(state.session.current.clock.remaining);
    const float denom = rem > 180.0f ? 210.0f : 180.0f;
    const float progress = std::clamp((denom - rem) / denom, 0.0f, 1.0f);
    impl_->weather_sample = evaluate_weather_cycle(
        impl_->weather_forecast,
        to_weather_cycle_period(per),
        progress);
    impl_->audio_director.sync_weather_ambience(impl_->weather_sample);
    if (ecs != nullptr && !suppress_ecs_mutation) {
        apply_weather_cycle_to_ecs(*ecs, impl_->weather_sample, allow_rebirth_fx);
    }
}

ClassicSpWeatherReportHostView ClassicHostSpRuntime::build_weather_report_view(ClassicLanguage lang) const {
    ClassicSpWeatherReportHostView out{};
    ClassicWeatherPhysicsConfig pcfg{};
    pcfg.classic_original = (impl_->difficulty == agy::DifficultyProfileId::original);
    pcfg.enable_weather_physics = impl_->weather_physics_enabled;
    const auto card = build_classic_weather_report_card(
        impl_->weather_forecast,
        lang,
        pcfg,
        impl_->has_weather_mod ? &impl_->weather_mod_config : nullptr);
    out.visible = true;
    out.right_to_left = card.right_to_left;
    out.wet_physics_active = card.wet_physics_active;
    out.has_transition = card.has_mid_match_transition;
    out.header_line = classic_story_utf8_to_wide(card.header_title) + L" \u00B7 " +
        classic_story_utf8_to_wide(card.stadium_stage_line);
    out.weather_pitch_line =
        classic_story_utf8_to_wide(card.kickoff_time_label) + L" \u00B7 " +
        classic_story_utf8_to_wide(card.weather_label) + L" \u00B7 " +
        classic_story_utf8_to_wide(card.pitch_label) + L" \u00B7 " +
        classic_story_utf8_to_wide(card.wind_label);
    out.transition_line = classic_story_utf8_to_wide(card.transition_forecast) + L" \u00B7 " +
        classic_story_utf8_to_wide(card.physics_badge);
    return out;
}

bool ClassicHostSpRuntime::load_or_fallback_user_config(
    const std::optional<std::filesystem::path>& config_path_override) {
    return impl_->load_user_config_internal(config_path_override, true);
}

bool ClassicHostSpRuntime::update_and_save_user_config(
    const ClassicSpUserConfigSnapshot& next_config,
    const std::optional<std::filesystem::path>& config_path_override) {
    const std::filesystem::path target = impl_->resolve_user_config_path(config_path_override);
    if (target.empty()) {
        return false;
    }

    ClassicUserConfig cand{};
    cand.format_version = next_config.format_version;
    cand.language = next_config.language;
    cand.fullscreen = next_config.fullscreen;
    cand.window_scale = next_config.window_scale;
    cand.aspect_mode = next_config.aspect_mode;
    cand.master_volume = next_config.master_volume;
    cand.bgm_volume = next_config.bgm_volume;
    cand.sfx_volume = next_config.sfx_volume;
    cand.muted = next_config.muted;
    cand.shader_preset = next_config.shader_preset;
    cand.weather_physics_opt_in = next_config.weather_physics_opt_in;
    cand.save_dir = next_config.save_dir;
    cand.last_mod_pack = next_config.last_mod_pack;
    cand.first_run_completed = next_config.first_run_completed;

    if (validate_classic_user_config(cand) != ClassicUserConfigError::ok) {
        return false;
    }
    if (save_classic_user_config_atomic(target, cand) != ClassicUserConfigError::ok) {
        return false;
    }

    if (config_path_override.has_value() && !config_path_override->empty()) {
        impl_->explicit_user_config_path = *config_path_override;
    }
    impl_->user_config = cand;
    impl_->user_config_load.config = cand;
    impl_->user_config_load.status = ClassicUserConfigError::ok;
    impl_->user_config_load.loaded_from_disk = true;
    impl_->user_config_load.used_fallback_defaults = false;
    impl_->user_config_load.config_path = target;
    impl_->user_config_load.verified_crc32 =
        classic_user_config_crc32(serialize_classic_user_config_payload_json(cand));
    impl_->user_config_load.diagnostic.clear();

    impl_->language = cand.language;
    impl_->level_panel.set_language(cand.language);
    impl_->highlights.set_language(cand.language);
    impl_->weather_physics_enabled = cand.weather_physics_opt_in;
    impl_->apply_user_config_to_audio_director();
    return true;
}

bool ClassicHostSpRuntime::sync_runtime_to_user_config(bool persist_atomic) {
    ClassicUserConfig cand = impl_->user_config;
    cand.language = impl_->language;
    cand.weather_physics_opt_in = impl_->weather_physics_enabled;
    const auto ad_snap = impl_->audio_director.snapshot();
    cand.master_volume = Impl::q12_to_pct(ad_snap.master_gain_q12);
    cand.sfx_volume = Impl::q12_to_pct(ad_snap.sfx_bus_gain_q12);
    cand.muted = impl_->audio_director.is_muted();
    if (impl_->save_dir.has_value() && cand.save_dir.empty()) {
        cand.save_dir = impl_->save_dir->u8string();
    }
    if (validate_classic_user_config(cand) != ClassicUserConfigError::ok) {
        return false;
    }
    if (!persist_atomic) {
        impl_->user_config = cand;
        impl_->user_config_load.config = cand;
        return true;
    }
    const std::filesystem::path target = impl_->resolve_user_config_path(std::nullopt);
    if (target.empty()) {
        return false;
    }
    if (save_classic_user_config_atomic(target, cand) != ClassicUserConfigError::ok) {
        return false;
    }
    impl_->user_config = cand;
    impl_->user_config_load.config = cand;
    impl_->user_config_load.status = ClassicUserConfigError::ok;
    impl_->user_config_load.loaded_from_disk = true;
    impl_->user_config_load.used_fallback_defaults = false;
    impl_->user_config_load.config_path = target;
    impl_->user_config_load.verified_crc32 =
        classic_user_config_crc32(serialize_classic_user_config_payload_json(cand));
    impl_->user_config_load.diagnostic.clear();
    return true;
}

ClassicSpUserConfigSnapshot ClassicHostSpRuntime::user_config_snapshot() const {
    ClassicSpUserConfigSnapshot out{};
    out.format_version = impl_->user_config.format_version;
    out.language = impl_->user_config.language;
    out.fullscreen = impl_->user_config.fullscreen;
    out.window_scale = impl_->user_config.window_scale;
    out.aspect_mode = impl_->user_config.aspect_mode;
    out.master_volume = impl_->user_config.master_volume;
    out.bgm_volume = impl_->user_config.bgm_volume;
    out.sfx_volume = impl_->user_config.sfx_volume;
    out.muted = impl_->user_config.muted;
    out.shader_preset = impl_->user_config.shader_preset;
    out.weather_physics_opt_in = impl_->user_config.weather_physics_opt_in;
    out.save_dir = impl_->user_config.save_dir;
    out.last_mod_pack = impl_->user_config.last_mod_pack;
    out.first_run_completed = impl_->user_config.first_run_completed;
    out.loaded_from_disk = impl_->user_config_load.loaded_from_disk;
    out.used_fallback_defaults = impl_->user_config_load.used_fallback_defaults;
    out.verified_crc32 = impl_->user_config_load.verified_crc32;
    out.config_path = impl_->user_config_load.config_path;
    return out;
}

void ClassicHostSpRuntime::set_audio_director_volumes(
    std::uint8_t master_percent,
    std::uint8_t sfx_percent,
    std::uint8_t ambience_percent,
    bool muted) {
    impl_->audio_director.set_master_gain_q12(Impl::pct_to_q12(master_percent));
    impl_->audio_director.set_sfx_bus_gain_q12(Impl::pct_to_q12(sfx_percent));
    impl_->audio_director.set_ambience_bus_gain_q12(Impl::pct_to_q12(ambience_percent));
    impl_->audio_director.set_muted(muted);
}

void ClassicHostSpRuntime::set_audio_director_headless_silent(bool silent) {
    impl_->audio_director.set_headless_silent(silent);
}

void ClassicHostSpRuntime::step_audio_director(
    const MatchRuntimeState& prev_state,
    const MatchRuntimeState& next_state,
    const ClassicMatchStats& prev_stats,
    const ClassicMatchStats& next_stats,
    const ClassicMatchFlowState& prev_flow,
    const ClassicMatchFlowState& next_flow,
    std::uint32_t elapsed_ms) {
    impl_->step_audio_from_transition(
        prev_state, next_state, prev_stats, next_stats, prev_flow, next_flow, elapsed_ms);
}

void ClassicHostSpRuntime::render_audio_director_mix(
    std::int16_t* interleaved_stereo_out,
    std::size_t frame_count) noexcept {
    if (!impl_) {
        return;
    }
    impl_->audio_director.render_mix_frame(interleaved_stereo_out, frame_count);
}

bool ClassicHostSpRuntime::play_animation_clip(std::string_view clip_id) {
    if (!impl_->anim_player.is_loaded()) {
        (void)impl_->anim_player.load_minimal_synthetic_pack();
    }
    const bool ok = impl_->anim_player.play_clip(clip_id);
    if (ok) {
        impl_->anim_was_duel_mode = false;
    }
    return ok;
}

bool ClassicHostSpRuntime::play_animation_timeline(std::string_view timeline_id) {
    if (!impl_->anim_player.is_loaded()) {
        (void)impl_->anim_player.load_minimal_synthetic_pack();
    }
    const bool ok = impl_->anim_player.play_timeline(timeline_id);
    if (ok) {
        impl_->anim_was_duel_mode = true;
    }
    return ok;
}

void ClassicHostSpRuntime::reset_animation_playback() {
    impl_->anim_player.reset_playback();
    impl_->anim_was_duel_mode = false;
}

void ClassicHostSpRuntime::set_animation_facing(bool primary_flip_x, bool secondary_flip_x) {
    impl_->anim_player.set_primary_facing_flip_x(primary_flip_x);
    impl_->anim_player.set_secondary_facing_flip_x(secondary_flip_x);
}

void ClassicHostSpRuntime::set_animation_ball_spin_speed_q12(std::int32_t speed_q12) {
    impl_->anim_player.set_ball_spin_speed_q12(speed_q12);
}

void ClassicHostSpRuntime::trigger_animation_hitstop(std::uint16_t freeze_ticks) {
    impl_->anim_player.trigger_hitstop(freeze_ticks);
}

void ClassicHostSpRuntime::step_animation_timeline(
    const MatchRuntimeState* state,
    std::uint32_t delta_ticks) {
    impl_->step_anim_from_state(state, delta_ticks);
}

ClassicSpAnimSampleHostView ClassicHostSpRuntime::sample_animation_timeline() const noexcept {
    ClassicSpAnimSampleHostView out{};
    if (!impl_) {
        return out;
    }
    out.loaded = impl_->anim_player.is_loaded();
    const auto s = impl_->anim_player.sample_pose();
    out.active = s.active;
    out.timeline_mode = s.timeline_mode;
    out.completed = s.completed;
    out.hitstop_active = s.hitstop_active;
    out.lane_mode = static_cast<std::uint8_t>(s.lane_mode);
    out.active_beat = static_cast<std::uint8_t>(s.active_beat);
    out.last_triggered_beat = static_cast<std::uint8_t>(s.last_triggered_beat);
    out.triggered_beat_mask = s.triggered_beat_mask;
    out.ball_spin_phase = s.ball_spin_phase;
    out.ball_spin_phase_count = s.ball_spin_phase_count;
    out.hitstop_remaining_ticks = s.hitstop_remaining_ticks;
    out.timeline_index = s.timeline_index;
    out.timeline_tick = s.timeline_tick;
    out.timeline_duration_ticks = s.timeline_duration_ticks;
    out.active_beat_age_ticks = s.active_beat_age_ticks;
    out.beat_trigger_count = s.beat_trigger_count;
    out.ball_spin_subphase_q12 = s.ball_spin_subphase_q12;
    out.split_divider_q12 = s.split_divider_q12;
    out.speed_lines_intensity_q12 = s.speed_lines_intensity_q12;
    out.shake_amplitude_q12 = s.shake_amplitude_q12;
    out.flash_alpha_q12 = s.flash_alpha_q12;
    out.timeline_progress_q12 = s.timeline_progress_q12;

    const auto copy_pose = [](const ClassicAnimSpritePose& src) noexcept {
        ClassicSpAnimPoseHostView dst{};
        dst.valid = src.valid;
        dst.flip_x = src.flip_x;
        dst.sheet_index = src.sheet_index;
        dst.clip_index = src.clip_index;
        dst.frame_index = src.frame_index;
        dst.next_frame_index = src.next_frame_index;
        dst.x = src.x;
        dst.y = src.y;
        dst.w = src.w;
        dst.h = src.h;
        dst.anchor_x = src.anchor_x;
        dst.anchor_y = src.anchor_y;
        dst.offset_x_q12 = src.offset_x_q12;
        dst.offset_y_q12 = src.offset_y_q12;
        dst.scale_x_q12 = src.scale_x_q12;
        dst.scale_y_q12 = src.scale_y_q12;
        dst.opacity_q12 = src.opacity_q12;
        dst.frame_progress_q12 = src.frame_progress_q12;
        dst.clip_progress_q12 = src.clip_progress_q12;
        dst.sheet_id_hash = src.sheet_id_hash;
        dst.clip_id_hash = src.clip_id_hash;
        return dst;
    };

    out.primary = copy_pose(s.primary);
    out.secondary = copy_pose(s.secondary);
    out.digest = s.digest;
    return out;
}

ClassicSpRuntimeStatusSnapshot ClassicHostSpRuntime::status_snapshot() const noexcept {
    ClassicSpRuntimeStatusSnapshot out{};
    if (!impl_) {
        return out;
    }
    out.language = impl_->language;
    out.difficulty = impl_->difficulty;
    out.initialized = impl_->initialized;
    out.has_save_dir = impl_->save_dir.has_value();
    out.user_config_loaded_from_disk = impl_->user_config_load.loaded_from_disk;
    out.user_config_used_fallback = impl_->user_config_load.used_fallback_defaults;
    out.weather_physics_enabled = impl_->weather_physics_enabled;
    out.user_config_crc32 = impl_->user_config_load.verified_crc32;

    const auto ad = impl_->audio_director.snapshot();
    out.audio_muted = impl_->audio_director.is_muted();
    out.audio_headless_silent = impl_->audio_director.is_headless_silent();
    out.active_sfx_slots = ad.active_sfx_slots;
    out.active_ambience_channels = ad.active_ambience_channels;
    out.active_weather_cue = static_cast<std::uint8_t>(ad.active_weather_cue);
    out.audio_master_gain_q12 = ad.master_gain_q12;
    out.audio_bgm_duck_q12 = ad.bgm_duck_q12;
    out.audio_triggered_count = ad.triggered_count;
    out.audio_ticks_elapsed = ad.ticks_elapsed;
    out.audio_events_routed = impl_->audio_events_routed;

    const auto anim = impl_->anim_player.sample_pose();
    out.anim_loaded = impl_->anim_player.is_loaded();
    out.anim_active = anim.active;
    out.anim_timeline_mode = anim.timeline_mode;
    out.anim_hitstop_active = anim.hitstop_active;
    out.anim_timeline_tick = anim.timeline_tick;
    out.anim_ticks_advanced = impl_->anim_ticks_advanced;
    out.anim_pose_digest = anim.digest;

    out.level_panel_pinned = impl_->level_panel_pinned;
    out.tutorial_enabled = impl_->tutorial.enabled;
    out.achievements_gallery_open = impl_->achievements_gallery_open;
    out.highlight_bookmark_count = impl_->highlights.bookmark_count();
    out.unlocked_achievement_count = impl_->achievements.unlocked_count();
    return out;
}

} // namespace captain
