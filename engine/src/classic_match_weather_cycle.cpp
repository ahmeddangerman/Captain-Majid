#include "captain/classic_match_weather_cycle.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace captain {
namespace {

struct TextTuple {
    const char* en;
    const char* ar;
    const char* ja;
};

constexpr const char* pick_utf8(ClassicLanguage lang, const TextTuple& t) noexcept {
    switch (lang) {
        case ClassicLanguage::english:
            return t.en;
        case ClassicLanguage::arabic:
            return t.ar;
        case ClassicLanguage::japanese:
            return t.ja;
    }
    return t.en;
}

struct StageWeatherSeed {
    std::uint8_t stage;
    MatchTimeOfDay kickoff_tod;
    MatchTimeOfDay target_tod;
    BroadcastWeatherCondition kickoff_weather;
    BroadcastWeatherCondition mid_match_weather;
    bool has_transition;
    WeatherCycleMatchPeriod transition_period;
    float transition_progress;
    PitchSurfaceCondition pitch;
    PitchSurfaceCondition mid_pitch;
    WindConditionKind wind;
    std::uint8_t wind_kmh;
    std::int16_t wind_deg;
    std::int8_t temp_c;
    std::uint8_t humidity_pct;
    std::uint8_t rain_prob_pct;
    TextTuple venue;
};

// Minimal default engine-test fixtures for stages 1..34.
// Authoring/creative weather scenarios belong to external JSON / mod packs loaded via
// parse_classic_weather_mod_json(...) and supplied to build_classic_match_weather_forecast(...).
constexpr std::array<StageWeatherSeed, kWeatherCycleStageCount> kStageWeatherSeeds{{
    // Act 1: Stages 1..6
    {1u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::calm, 6u, 240, 26, 48u, 10u,
     {"Stadium 1 (Default Fixture)", "ملعب المرحلة \u20661\u2069", "第\u20661\u2069戦スタジアム"}},
    {2u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 14u, 210, 27, 50u, 15u,
     {"Stadium 2 (Default Fixture)", "ملعب المرحلة \u20662\u2069", "第\u20662\u2069戦スタジアム"}},
    {3u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 12u, 180, 23, 56u, 15u,
     {"Stadium 3 (Default Fixture)", "ملعب المرحلة \u20663\u2069", "第\u20663\u2069戦スタジアム"}},
    {4u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::light_rain, true,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::wet,
     WindConditionKind::gusty, 24u, 290, 24, 72u, 75u,
     {"Stadium 4 (Default Fixture)", "ملعب المرحلة \u20664\u2069", "第\u20664\u2069戦スタジアム"}},
    {5u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::light_rain, BroadcastWeatherCondition::light_rain, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::wet, PitchSurfaceCondition::wet,
     WindConditionKind::gusty, 26u, 260, 21, 84u, 85u,
     {"Stadium 5 (Default Fixture)", "ملعب المرحلة \u20665\u2069", "第\u20665\u2069戦スタジアム"}},
    {6u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 13u, 225, 22, 58u, 20u,
     {"Stadium 6 (Default Fixture)", "ملعب المرحلة \u20666\u2069", "第\u20666\u2069戦スタジアム"}},

    // Act 2: Stages 7..15
    {7u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::calm, 7u, 150, 22, 46u, 10u,
     {"Stadium 7 (Default Fixture)", "ملعب المرحلة \u20667\u2069", "第\u20667\u2069戦スタジアム"}},
    {8u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::gusty, 28u, 315, 20, 44u, 15u,
     {"Stadium 8 (Default Fixture)", "ملعب المرحلة \u20668\u2069", "第\u20668\u2069戦スタジアム"}},
    {9u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::fog, true,
     WeatherCycleMatchPeriod::second_half, 0.30f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::damp,
     WindConditionKind::breezy, 15u, 120, 18, 76u, 25u,
     {"Stadium 9 (Default Fixture)", "ملعب المرحلة \u20669\u2069", "第\u20669\u2069戦スタジアム"}},
    {10u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::light_rain, BroadcastWeatherCondition::heavy_rain, true,
     WeatherCycleMatchPeriod::second_half, 0.20f,
     PitchSurfaceCondition::damp, PitchSurfaceCondition::slick,
     WindConditionKind::gusty, 27u, 200, 17, 90u, 90u,
     {"Stadium 10 (Default Fixture)", "ملعب المرحلة \u206610\u2069", "第\u206610\u2069戦スタジアム"}},
    {11u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::snow, BroadcastWeatherCondition::snow, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::slick, PitchSurfaceCondition::slick,
     WindConditionKind::gale, 38u, 350, -1, 82u, 70u,
     {"Stadium 11 (Default Fixture)", "ملعب المرحلة \u206611\u2069", "第\u206611\u2069戦スタジアム"}},
    {12u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::light_rain, true,
     WeatherCycleMatchPeriod::extra_time_1, 0.15f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::wet,
     WindConditionKind::gusty, 22u, 250, 19, 70u, 60u,
     {"Stadium 12 (Default Fixture)", "ملعب المرحلة \u206612\u2069", "第\u206612\u2069戦スタジアム"}},
    {13u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::calm, 8u, 170, 21, 52u, 10u,
     {"Stadium 13 (Default Fixture)", "ملعب المرحلة \u206613\u2069", "第\u206613\u2069戦スタジアム"}},
    {14u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::fog, BroadcastWeatherCondition::fog, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::damp, PitchSurfaceCondition::damp,
     WindConditionKind::calm, 9u, 90, 16, 86u, 30u,
     {"Stadium 14 (Default Fixture)", "ملعب المرحلة \u206614\u2069", "第\u206614\u2069戦スタジアム"}},
    {15u, MatchTimeOfDay::night, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 16u, 270, 14, 54u, 15u,
     {"Stadium 15 (Default Fixture)", "ملعب المرحلة \u206615\u2069", "第\u206615\u2069戦スタジアム"}},

    // Act 3: Stages 16..34
    {16u, MatchTimeOfDay::afternoon, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 14u, 230, 23, 50u, 15u,
     {"Stadium 16 (Default Fixture)", "ملعب المرحلة \u206616\u2069", "第\u206616\u2069戦スタジアム"}},
    {17u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 18u, 195, 28, 36u, 5u,
     {"Stadium 17 (Default Fixture)", "ملعب المرحلة \u206617\u2069", "第\u206617\u2069戦スタジアム"}},
    {18u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::light_rain, true,
     WeatherCycleMatchPeriod::second_half, 0.35f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::damp,
     WindConditionKind::breezy, 17u, 160, 24, 74u, 65u,
     {"Stadium 18 (Default Fixture)", "ملعب المرحلة \u206618\u2069", "第\u206618\u2069戦スタジアム"}},
    {19u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::gusty, 26u, 300, 29, 34u, 5u,
     {"Stadium 19 (Default Fixture)", "ملعب المرحلة \u206619\u2069", "第\u206619\u2069戦スタジアム"}},
    {20u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::fog, BroadcastWeatherCondition::fog, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::damp, PitchSurfaceCondition::damp,
     WindConditionKind::calm, 10u, 60, 15, 85u, 25u,
     {"Stadium 20 (Default Fixture)", "ملعب المرحلة \u206620\u2069", "第\u206620\u2069戦スタジアム"}},
    {21u, MatchTimeOfDay::night, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 14u, 215, 26, 40u, 10u,
     {"Stadium 21 (Default Fixture)", "ملعب المرحلة \u206621\u2069", "第\u206621\u2069戦スタジアム"}},
    {22u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::heavy_rain, BroadcastWeatherCondition::heavy_rain, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::slick, PitchSurfaceCondition::slick,
     WindConditionKind::gale, 40u, 285, 19, 95u, 95u,
     {"Stadium 22 (Default Fixture)", "ملعب المرحلة \u206622\u2069", "第\u206622\u2069戦スタジアム"}},
    {23u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::calm, 8u, 135, 28, 52u, 15u,
     {"Stadium 23 (Default Fixture)", "ملعب المرحلة \u206623\u2069", "第\u206623\u2069戦スタジアム"}},
    {24u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 15u, 255, 24, 54u, 15u,
     {"Stadium 24 (Default Fixture)", "ملعب المرحلة \u206624\u2069", "第\u206624\u2069戦スタジアム"}},
    {25u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::fog, BroadcastWeatherCondition::light_rain, true,
     WeatherCycleMatchPeriod::second_half, 0.20f,
     PitchSurfaceCondition::damp, PitchSurfaceCondition::wet,
     WindConditionKind::gusty, 29u, 280, 13, 88u, 80u,
     {"Stadium 25 (Default Fixture)", "ملعب المرحلة \u206625\u2069", "第\u206625\u2069戦スタジアム"}},
    {26u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::snow, BroadcastWeatherCondition::snow, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::slick, PitchSurfaceCondition::slick,
     WindConditionKind::gusty, 30u, 10, 1, 80u, 65u,
     {"Stadium 26 (Default Fixture)", "ملعب المرحلة \u206626\u2069", "第\u206626\u2069戦スタジアム"}},
    {27u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::calm, 7u, 200, 18, 55u, 15u,
     {"Stadium 27 (Default Fixture)", "ملعب المرحلة \u206627\u2069", "第\u206627\u2069戦スタジアム"}},
    {28u, MatchTimeOfDay::afternoon, MatchTimeOfDay::sunset,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 16u, 190, 27, 38u, 10u,
     {"Stadium 28 (Default Fixture)", "ملعب المرحلة \u206628\u2069", "第\u206628\u2069戦スタジアム"}},
    {29u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::fog, true,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::damp,
     WindConditionKind::breezy, 14u, 165, 19, 77u, 30u,
     {"Stadium 29 (Default Fixture)", "ملعب المرحلة \u206629\u2069", "第\u206629\u2069戦スタジアム"}},
    {30u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::light_rain, BroadcastWeatherCondition::light_rain, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::wet, PitchSurfaceCondition::wet,
     WindConditionKind::gusty, 25u, 275, 15, 86u, 85u,
     {"Stadium 30 (Default Fixture)", "ملعب المرحلة \u206630\u2069", "第\u206630\u2069戦スタジアム"}},
    {31u, MatchTimeOfDay::afternoon, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::heavy_rain, true,
     WeatherCycleMatchPeriod::second_half, 0.30f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::slick,
     WindConditionKind::gale, 36u, 295, 21, 88u, 85u,
     {"Stadium 31 (Default Fixture)", "ملعب المرحلة \u206631\u2069", "第\u206631\u2069戦スタジアム"}},
    {32u, MatchTimeOfDay::sunset, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 13u, 220, 22, 52u, 15u,
     {"Stadium 32 (Default Fixture)", "ملعب المرحلة \u206632\u2069", "第\u206632\u2069戦スタジアム"}},
    {33u, MatchTimeOfDay::night, MatchTimeOfDay::night,
     BroadcastWeatherCondition::heavy_rain, BroadcastWeatherCondition::heavy_rain, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::slick, PitchSurfaceCondition::slick,
     WindConditionKind::gale, 42u, 310, 12, 96u, 95u,
     {"Stadium 33 (Default Fixture)", "ملعب المرحلة \u206633\u2069", "第\u206633\u2069戦スタジアム"}},
    {34u, MatchTimeOfDay::afternoon, MatchTimeOfDay::night,
     BroadcastWeatherCondition::clear, BroadcastWeatherCondition::clear, false,
     WeatherCycleMatchPeriod::second_half, 0.25f,
     PitchSurfaceCondition::dry, PitchSurfaceCondition::dry,
     WindConditionKind::breezy, 14u, 245, 24, 50u, 10u,
     {"Stadium 34 (Default Fixture)", "ملعب المرحلة \u206634\u2069", "第\u206634\u2069戦スタジアム"}}
}};

constexpr float clamp01(float v) noexcept {
    if (!(v >= 0.0f)) {
        return 0.0f;
    }
    if (v >= 1.0f) {
        return 1.0f;
    }
    return v;
}

constexpr float smoothstep01(float t) noexcept {
    const float c = clamp01(t);
    return c * c * (3.0f - 2.0f * c);
}

constexpr std::uint8_t clamp_stage(std::uint8_t stage) noexcept {
    if (stage < kWeatherCycleMinStage) {
        return kWeatherCycleMinStage;
    }
    if (stage > kWeatherCycleMaxStage) {
        return kWeatherCycleMaxStage;
    }
    return stage;
}

constexpr std::uint32_t mix_seed32(std::uint32_t x) noexcept {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

constexpr PitchSurfaceCondition default_pitch_for_weather(BroadcastWeatherCondition w) noexcept {
    switch (w) {
        case BroadcastWeatherCondition::clear:
            return PitchSurfaceCondition::dry;
        case BroadcastWeatherCondition::fog:
            return PitchSurfaceCondition::damp;
        case BroadcastWeatherCondition::light_rain:
            return PitchSurfaceCondition::wet;
        case BroadcastWeatherCondition::heavy_rain:
        case BroadcastWeatherCondition::snow:
            return PitchSurfaceCondition::slick;
    }
    return PitchSurfaceCondition::dry;
}

constexpr WindConditionKind default_wind_for_speed(std::uint8_t kmh) noexcept {
    if (kmh < 10u) {
        return WindConditionKind::calm;
    }
    if (kmh < 20u) {
        return WindConditionKind::breezy;
    }
    if (kmh < 33u) {
        return WindConditionKind::gusty;
    }
    return WindConditionKind::gale;
}

constexpr float map_period_to_global(WeatherCycleMatchPeriod period, float p) noexcept {
    const float t = clamp01(p);
    switch (period) {
        case WeatherCycleMatchPeriod::first_half:
            return 0.00f + 0.36f * t;
        case WeatherCycleMatchPeriod::halftime:
            return 0.36f + 0.06f * t;
        case WeatherCycleMatchPeriod::second_half:
            return 0.42f + 0.36f * t;
        case WeatherCycleMatchPeriod::extra_time_1:
            return 0.78f + 0.08f * t;
        case WeatherCycleMatchPeriod::extra_time_2:
            return 0.86f + 0.08f * t;
        case WeatherCycleMatchPeriod::penalty_shootout:
            return 0.94f + 0.06f * t;
    }
    return 0.0f;
}

constexpr StadiumWeatherKind stadium_weather_for(
    MatchTimeOfDay tod,
    BroadcastWeatherCondition weather) noexcept {
    switch (weather) {
        case BroadcastWeatherCondition::light_rain:
        case BroadcastWeatherCondition::heavy_rain:
            return StadiumWeatherKind::stadium_rain;
        case BroadcastWeatherCondition::snow:
            return StadiumWeatherKind::stadium_snow;
        case BroadcastWeatherCondition::fog:
            return StadiumWeatherKind::fog_derby;
        case BroadcastWeatherCondition::clear:
        default:
            switch (tod) {
                case MatchTimeOfDay::afternoon:
                    return StadiumWeatherKind::clear;
                case MatchTimeOfDay::sunset:
                    return StadiumWeatherKind::dusk_sunset;
                case MatchTimeOfDay::night:
                    return StadiumWeatherKind::night_championship;
            }
            return StadiumWeatherKind::clear;
    }
}

constexpr AmbientLightRigPresetId light_rig_for(
    MatchTimeOfDay tod,
    BroadcastWeatherCondition weather) noexcept {
    if (tod == MatchTimeOfDay::night) {
        return AmbientLightRigPresetId::floodlight_night;
    }
    if (weather == BroadcastWeatherCondition::light_rain ||
        weather == BroadcastWeatherCondition::heavy_rain ||
        weather == BroadcastWeatherCondition::snow ||
        weather == BroadcastWeatherCondition::fog) {
        return AmbientLightRigPresetId::overcast_fog;
    }
    if (tod == MatchTimeOfDay::sunset) {
        return AmbientLightRigPresetId::sunset_amber;
    }
    return AmbientLightRigPresetId::daylight;
}

constexpr float precipitation_for_weather(BroadcastWeatherCondition weather) noexcept {
    switch (weather) {
        case BroadcastWeatherCondition::clear:
        case BroadcastWeatherCondition::fog:
            return 0.0f;
        case BroadcastWeatherCondition::light_rain:
            return 0.45f;
        case BroadcastWeatherCondition::heavy_rain:
            return 0.95f;
        case BroadcastWeatherCondition::snow:
            return 0.65f;
    }
    return 0.0f;
}

constexpr float fog_density_for_weather(BroadcastWeatherCondition weather) noexcept {
    switch (weather) {
        case BroadcastWeatherCondition::clear:
            return 0.0f;
        case BroadcastWeatherCondition::light_rain:
            return 0.12f;
        case BroadcastWeatherCondition::heavy_rain:
            return 0.25f;
        case BroadcastWeatherCondition::snow:
            return 0.30f;
        case BroadcastWeatherCondition::fog:
            return 0.78f;
    }
    return 0.0f;
}

constexpr float base_floodlight_for_tod(MatchTimeOfDay tod) noexcept {
    switch (tod) {
        case MatchTimeOfDay::afternoon:
            return 0.0f;
        case MatchTimeOfDay::sunset:
            return 0.45f;
        case MatchTimeOfDay::night:
            return 0.92f;
    }
    return 0.0f;
}

std::string wrap_rtl_isolate(std::string_view token, bool rtl) {
    if (!rtl) {
        return std::string(token);
    }
    std::string out;
    out.reserve(token.size() + 6u);
    out += "\xE2\x81\xA6"; // U+2066 LRI
    out += token;
    out += "\xE2\x81\xA9"; // U+2069 PDI
    return out;
}

std::string format_int_token(std::int32_t value, bool rtl) {
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(value));
    return wrap_rtl_isolate(buf, rtl);
}

std::string json_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8u);
    out.push_back('"');
    for (unsigned char ch : text) {
        switch (ch) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (ch < 0x20u) {
                    char hex[8]{};
                    std::snprintf(hex, sizeof(hex), "\\u%04x", static_cast<unsigned>(ch));
                    out += hex;
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
    return out;
}

std::uint64_t fnv1a_step(std::uint64_t h, std::string_view bytes) noexcept {
    for (unsigned char c : bytes) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

void append_json_float(std::string& out, float v) {
    char buf[32]{};
    const float safe = std::isfinite(v) ? v : 0.0f;
    std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(safe));
    out += buf;
}

void append_json_int(std::string& out, std::int64_t v) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(v));
    out += buf;
}

std::string format_forecast_json_inline(const ClassicMatchWeatherForecast& f) {
    std::string out;
    out.reserve(256u);
    out += "{\"stage\":";
    append_json_int(out, f.stage);
    out += ",\"kickoff_time_of_day\":";
    out += json_escape(to_string(f.kickoff_time_of_day));
    out += ",\"target_time_of_day\":";
    out += json_escape(to_string(f.target_time_of_day));
    out += ",\"kickoff_weather\":";
    out += json_escape(to_string(f.kickoff_weather));
    out += ",\"mid_match_weather\":";
    out += json_escape(to_string(f.mid_match_weather));
    out += ",\"pitch_condition\":";
    out += json_escape(to_string(f.pitch_condition));
    out += ",\"wind_condition\":";
    out += json_escape(to_string(f.wind_condition));
    out += ",\"has_mid_match_transition\":";
    out += (f.has_mid_match_transition ? "true" : "false");
    out += "}";
    return out;
}

bool is_valid_utf8(std::string_view s) noexcept {
    std::size_t i = 0u;
    const std::size_t n = s.size();
    while (i < n) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c <= 0x7Fu) {
            ++i;
        } else if ((c & 0xE0u) == 0xC0u) {
            if (i + 1u >= n || c < 0xC2u) return false;
            const auto c1 = static_cast<unsigned char>(s[i + 1u]);
            if ((c1 & 0xC0u) != 0x80u) return false;
            i += 2u;
        } else if ((c & 0xF0u) == 0xE0u) {
            if (i + 2u >= n) return false;
            const auto c1 = static_cast<unsigned char>(s[i + 1u]);
            const auto c2 = static_cast<unsigned char>(s[i + 2u]);
            if ((c1 & 0xC0u) != 0x80u || (c2 & 0xC0u) != 0x80u) return false;
            if (c == 0xE0u && c1 < 0xA0u) return false;
            if (c == 0xEDu && c1 >= 0xA0u) return false;
            i += 3u;
        } else if ((c & 0xF8u) == 0xF0u) {
            if (i + 3u >= n || c > 0xF4u) return false;
            const auto c1 = static_cast<unsigned char>(s[i + 1u]);
            const auto c2 = static_cast<unsigned char>(s[i + 2u]);
            const auto c3 = static_cast<unsigned char>(s[i + 3u]);
            if ((c1 & 0xC0u) != 0x80u || (c2 & 0xC0u) != 0x80u || (c3 & 0xC0u) != 0x80u) return false;
            if (c == 0xF0u && c1 < 0x90u) return false;
            if (c == 0xF4u && c1 > 0x8Fu) return false;
            i += 4u;
        } else {
            return false;
        }
    }
    return true;
}

bool has_balanced_bidi_isolates(std::string_view utf8) noexcept {
    int depth = 0;
    for (std::size_t i = 0u; i + 2u < utf8.size(); ++i) {
        const auto b0 = static_cast<unsigned char>(utf8[i]);
        const auto b1 = static_cast<unsigned char>(utf8[i + 1u]);
        const auto b2 = static_cast<unsigned char>(utf8[i + 2u]);
        if (b0 == 0xE2u && b1 == 0x81u) {
            if (b2 == 0xA6u || b2 == 0xA7u || b2 == 0xA8u) {
                ++depth;
            } else if (b2 == 0xA9u) {
                --depth;
                if (depth < 0) {
                    return false;
                }
            }
        }
    }
    return depth == 0;
}

bool contains_arabic_script(std::string_view utf8) noexcept {
    for (std::size_t i = 0u; i + 1u < utf8.size(); ++i) {
        const auto b0 = static_cast<unsigned char>(utf8[i]);
        const auto b1 = static_cast<unsigned char>(utf8[i + 1u]);
        if (b0 >= 0xD8u && b0 <= 0xDBu && (b1 & 0xC0u) == 0x80u) {
            return true;
        }
    }
    return false;
}

bool contains_japanese_script(std::string_view utf8) noexcept {
    for (std::size_t i = 0u; i + 2u < utf8.size(); ++i) {
        const auto b0 = static_cast<unsigned char>(utf8[i]);
        const auto b1 = static_cast<unsigned char>(utf8[i + 1u]);
        const auto b2 = static_cast<unsigned char>(utf8[i + 2u]);
        if ((b0 >= 0xE3u && b0 <= 0xE9u) && (b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
            return true;
        }
    }
    return false;
}

const ClassicWeatherStageOverride* find_stage_override(
    const ClassicWeatherModPackConfig* mod_config,
    std::uint8_t stage) noexcept {
    if (mod_config == nullptr) {
        return nullptr;
    }
    const ClassicWeatherStageOverride* fallback = nullptr;
    for (const auto& entry : mod_config->overrides) {
        if (entry.stage == stage) {
            return &entry;
        }
        if (entry.stage == 0u && fallback == nullptr) {
            fallback = &entry;
        }
    }
    return fallback;
}

std::string_view pick_localized_override(
    const ClassicWeatherLocalizedOverride& loc,
    ClassicLanguage language) noexcept {
    switch (language) {
        case ClassicLanguage::english:
            return loc.en;
        case ClassicLanguage::arabic:
            return loc.ar;
        case ClassicLanguage::japanese:
            return loc.ja;
    }
    return loc.en;
}

// Lightweight recursive-descent JSON reader for mod-pack weather overrides.
class WeatherJsonCursor {
public:
    explicit WeatherJsonCursor(std::string_view src) noexcept : src_(src) {}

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

    bool eof() noexcept {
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

    char peek() noexcept {
        skip_ws();
        return pos_ < src_.size() ? src_[pos_] : '\0';
    }

    bool parse_string(std::string& out, std::string& err) {
        skip_ws();
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            err = "expected JSON string";
            return false;
        }
        ++pos_;
        std::string tmp;
        while (pos_ < src_.size()) {
            const unsigned char ch = static_cast<unsigned char>(src_[pos_++]);
            if (ch == '"') {
                if (!is_valid_utf8(tmp)) {
                    err = "invalid UTF-8 in JSON string";
                    return false;
                }
                out = std::move(tmp);
                return true;
            }
            if (ch < 0x20u) {
                err = "unescaped control character in JSON string";
                return false;
            }
            if (ch != '\\') {
                tmp.push_back(static_cast<char>(ch));
                continue;
            }
            if (pos_ >= src_.size()) {
                err = "unterminated JSON escape";
                return false;
            }
            const char esc = src_[pos_++];
            switch (esc) {
                case '"': tmp.push_back('"'); break;
                case '\\': tmp.push_back('\\'); break;
                case '/': tmp.push_back('/'); break;
                case 'b': tmp.push_back('\b'); break;
                case 'f': tmp.push_back('\f'); break;
                case 'n': tmp.push_back('\n'); break;
                case 'r': tmp.push_back('\r'); break;
                case 't': tmp.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = 0u;
                    if (!parse_hex4(cp)) {
                        err = "invalid \\uXXXX escape";
                        return false;
                    }
                    if (cp >= 0xD800u && cp <= 0xDBFFu) {
                        if (pos_ + 2u <= src_.size() && src_[pos_] == '\\' && src_[pos_ + 1u] == 'u') {
                            pos_ += 2u;
                            std::uint32_t low = 0u;
                            if (!parse_hex4(low) || low < 0xDC00u || low > 0xDFFFu) {
                                err = "invalid UTF-16 surrogate pair";
                                return false;
                            }
                            cp = 0x10000u + (((cp - 0xD800u) << 10u) | (low - 0xDC00u));
                        } else {
                            err = "unpaired high surrogate";
                            return false;
                        }
                    } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                        err = "unpaired low surrogate";
                        return false;
                    }
                    append_utf8(tmp, cp);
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

    bool parse_bool(bool& out, std::string& err) noexcept {
        skip_ws();
        if (src_.substr(pos_, 4u) == "true") {
            pos_ += 4u;
            out = true;
            return true;
        }
        if (src_.substr(pos_, 5u) == "false") {
            pos_ += 5u;
            out = false;
            return true;
        }
        err = "expected boolean";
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
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == '.' || src_[pos_] == 'e' || src_[pos_] == 'E')) {
            err = "expected integer, got floating-point number";
            return false;
        }
        const std::string token(src_.substr(start, pos_ - start));
        char* end_ptr = nullptr;
        const long long v = std::strtoll(token.c_str(), &end_ptr, 10);
        if (end_ptr == nullptr || *end_ptr != '\0') {
            err = "invalid integer literal";
            return false;
        }
        out = static_cast<std::int64_t>(v);
        return true;
    }

    bool parse_double(double& out, std::string& err) noexcept {
        skip_ws();
        const std::size_t start = pos_;
        if (pos_ < src_.size() && src_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            err = "expected number";
            return false;
        }
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
        if (pos_ < src_.size() && src_[pos_] == '.') {
            ++pos_;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                err = "invalid fractional number";
                return false;
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                err = "invalid exponent";
                return false;
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }
        const std::string token(src_.substr(start, pos_ - start));
        char* end_ptr = nullptr;
        const double v = std::strtod(token.c_str(), &end_ptr);
        if (end_ptr == nullptr || *end_ptr != '\0' || !std::isfinite(v)) {
            err = "invalid numeric literal";
            return false;
        }
        out = v;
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

bool parse_localized_override_obj(
    WeatherJsonCursor& cur,
    ClassicWeatherLocalizedOverride& out,
    std::string& err) {
    if (!cur.consume('{')) {
        err = "expected localized object";
        return false;
    }
    ClassicWeatherLocalizedOverride tmp{};
    if (cur.consume('}')) {
        out = std::move(tmp);
        return true;
    }
    while (true) {
        std::string key;
        if (!cur.parse_string(key, err)) {
            return false;
        }
        if (!cur.consume(':')) {
            err = "expected ':' in localized object";
            return false;
        }
        std::string val;
        if (!cur.parse_string(val, err)) {
            return false;
        }
        if (key == "en") {
            tmp.en = std::move(val);
        } else if (key == "ar") {
            tmp.ar = std::move(val);
        } else if (key == "ja") {
            tmp.ja = std::move(val);
        } else {
            err = "unknown localized field: " + key;
            return false;
        }
        if (cur.consume('}')) {
            break;
        }
        if (!cur.consume(',')) {
            err = "expected ',' or '}' in localized object";
            return false;
        }
    }
    out = std::move(tmp);
    return true;
}

bool parse_stage_override_obj(
    WeatherJsonCursor& cur,
    ClassicWeatherStageOverride& out,
    std::string& err) {
    if (!cur.consume('{')) {
        err = "expected stage override object";
        return false;
    }
    ClassicWeatherStageOverride tmp{};
    if (cur.consume('}')) {
        out = std::move(tmp);
        return true;
    }
    while (true) {
        std::string key;
        if (!cur.parse_string(key, err)) {
            return false;
        }
        if (!cur.consume(':')) {
            err = "expected ':' after stage field";
            return false;
        }
        if (key == "stage") {
            std::int64_t v = 0;
            if (!cur.parse_int64(v, err)) return false;
            if (v < 0 || v > static_cast<std::int64_t>(kWeatherCycleMaxStage)) {
                err = "stage out of range 0..34";
                return false;
            }
            tmp.stage = static_cast<std::uint8_t>(v);
        } else if (key == "kickoff_time_of_day") {
            std::string s;
            MatchTimeOfDay v{};
            if (!cur.parse_string(s, err)) return false;
            if (!parse_match_time_of_day(s, v)) {
                err = "invalid kickoff_time_of_day";
                return false;
            }
            tmp.kickoff_time_of_day = v;
        } else if (key == "target_time_of_day") {
            std::string s;
            MatchTimeOfDay v{};
            if (!cur.parse_string(s, err)) return false;
            if (!parse_match_time_of_day(s, v)) {
                err = "invalid target_time_of_day";
                return false;
            }
            tmp.target_time_of_day = v;
        } else if (key == "kickoff_weather") {
            std::string s;
            BroadcastWeatherCondition v{};
            if (!cur.parse_string(s, err)) return false;
            if (!parse_broadcast_weather_condition(s, v)) {
                err = "invalid kickoff_weather";
                return false;
            }
            tmp.kickoff_weather = v;
        } else if (key == "mid_match_weather") {
            std::string s;
            BroadcastWeatherCondition v{};
            if (!cur.parse_string(s, err)) return false;
            if (!parse_broadcast_weather_condition(s, v)) {
                err = "invalid mid_match_weather";
                return false;
            }
            tmp.mid_match_weather = v;
        } else if (key == "pitch_condition") {
            std::string s;
            PitchSurfaceCondition v{};
            if (!cur.parse_string(s, err)) return false;
            if (!parse_pitch_surface_condition(s, v)) {
                err = "invalid pitch_condition";
                return false;
            }
            tmp.pitch_condition = v;
        } else if (key == "mid_match_pitch_condition") {
            std::string s;
            PitchSurfaceCondition v{};
            if (!cur.parse_string(s, err)) return false;
            if (!parse_pitch_surface_condition(s, v)) {
                err = "invalid mid_match_pitch_condition";
                return false;
            }
            tmp.mid_match_pitch_condition = v;
        } else if (key == "wind_condition") {
            std::string s;
            WindConditionKind v{};
            if (!cur.parse_string(s, err)) return false;
            if (!parse_wind_condition_kind(s, v)) {
                err = "invalid wind_condition";
                return false;
            }
            tmp.wind_condition = v;
        } else if (key == "wind_speed_kmh") {
            std::int64_t v = 0;
            if (!cur.parse_int64(v, err)) return false;
            if (v < 0 || v > 120) {
                err = "wind_speed_kmh out of range 0..120";
                return false;
            }
            tmp.wind_speed_kmh = static_cast<std::uint8_t>(v);
        } else if (key == "wind_dir_deg") {
            std::int64_t v = 0;
            if (!cur.parse_int64(v, err)) return false;
            if (v < -360 || v > 360) {
                err = "wind_dir_deg out of range -360..360";
                return false;
            }
            tmp.wind_dir_deg = static_cast<std::int16_t>(v);
        } else if (key == "temperature_celsius") {
            std::int64_t v = 0;
            if (!cur.parse_int64(v, err)) return false;
            if (v < -40 || v > 55) {
                err = "temperature_celsius out of range -40..55";
                return false;
            }
            tmp.temperature_celsius = static_cast<std::int8_t>(v);
        } else if (key == "humidity_pct") {
            std::int64_t v = 0;
            if (!cur.parse_int64(v, err)) return false;
            if (v < 0 || v > 100) {
                err = "humidity_pct out of range 0..100";
                return false;
            }
            tmp.humidity_pct = static_cast<std::uint8_t>(v);
        } else if (key == "rain_probability_pct") {
            std::int64_t v = 0;
            if (!cur.parse_int64(v, err)) return false;
            if (v < 0 || v > 100) {
                err = "rain_probability_pct out of range 0..100";
                return false;
            }
            tmp.rain_probability_pct = static_cast<std::uint8_t>(v);
        } else if (key == "has_mid_match_transition") {
            bool b = false;
            if (!cur.parse_bool(b, err)) return false;
            tmp.has_mid_match_transition = b;
        } else if (key == "transition_period") {
            std::string s;
            WeatherCycleMatchPeriod v{};
            if (!cur.parse_string(s, err)) return false;
            if (!parse_weather_cycle_match_period(s, v)) {
                err = "invalid transition_period";
                return false;
            }
            tmp.transition_period = v;
        } else if (key == "transition_period_progress") {
            double d = 0.0;
            if (!cur.parse_double(d, err)) return false;
            if (d < 0.0 || d > 1.0) {
                err = "transition_period_progress out of range 0..1";
                return false;
            }
            tmp.transition_period_progress = static_cast<float>(d);
        } else if (key == "venue") {
            ClassicWeatherLocalizedOverride loc{};
            if (!parse_localized_override_obj(cur, loc, err)) return false;
            tmp.venue = std::move(loc);
        } else if (key == "transition_note") {
            ClassicWeatherLocalizedOverride loc{};
            if (!parse_localized_override_obj(cur, loc, err)) return false;
            tmp.transition_note = std::move(loc);
        } else {
            err = "unknown weather override field: " + key;
            return false;
        }

        if (cur.consume('}')) {
            break;
        }
        if (!cur.consume(',')) {
            err = "expected ',' or '}' in stage override object";
            return false;
        }
    }
    out = std::move(tmp);
    return true;
}

constexpr TextTuple kTimeOfDayLabels[3] = {
    {"Afternoon", "بعد الظهر", "昼"},
    {"Golden Dusk", "غسق ذهبي", "夕暮れ"},
    {"Night Floodlights", "أضواء ليلية", "ナイター"}
};

constexpr TextTuple kWeatherLabels[5] = {
    {"Clear", "صافٍ", "快晴"},
    {"Light Rain", "مطر خفيف", "小雨"},
    {"Heavy Rain", "أمطار غزيرة", "豪雨"},
    {"Snow", "ثلوج", "雪"},
    {"Fog", "ضباب كثيف", "濃霧"}
};

constexpr TextTuple kPitchLabels[4] = {
    {"Dry", "جافة", "良（乾燥）"},
    {"Damp", "ندية", "やや湿"},
    {"Wet", "مبللة", "重（濡れ）"},
    {"Slick", "زلقة", "不良（スリップ）"}
};

constexpr TextTuple kWindLabels[4] = {
    {"Calm", "هادئة", "穏やか"},
    {"Breezy", "معتدلة", "やや強い"},
    {"Gusty", "عاصفة", "強風"},
    {"Gale", "شديدة", "暴風"}
};

constexpr TextTuple kPeriodLabels[6] = {
    {"1st half", "الشوط الأول", "前半"},
    {"halftime", "الاستراحة", "ハーフタイム"},
    {"2nd half", "الشوط الثاني", "後半"},
    {"extra time 1", "الشوط الإضافي الأول", "延長前半"},
    {"extra time 2", "الشوط الإضافي الثاني", "延長後半"},
    {"shootout", "ركلات الترجيح", "PK戦"}
};

} // namespace

std::string_view to_string(MatchTimeOfDay value) noexcept {
    switch (value) {
        case MatchTimeOfDay::afternoon: return "afternoon";
        case MatchTimeOfDay::sunset: return "sunset";
        case MatchTimeOfDay::night: return "night";
    }
    return "afternoon";
}

std::string_view to_string(BroadcastWeatherCondition value) noexcept {
    switch (value) {
        case BroadcastWeatherCondition::clear: return "clear";
        case BroadcastWeatherCondition::light_rain: return "light_rain";
        case BroadcastWeatherCondition::heavy_rain: return "heavy_rain";
        case BroadcastWeatherCondition::snow: return "snow";
        case BroadcastWeatherCondition::fog: return "fog";
    }
    return "clear";
}

std::string_view to_string(PitchSurfaceCondition value) noexcept {
    switch (value) {
        case PitchSurfaceCondition::dry: return "dry";
        case PitchSurfaceCondition::damp: return "damp";
        case PitchSurfaceCondition::wet: return "wet";
        case PitchSurfaceCondition::slick: return "slick";
    }
    return "dry";
}

std::string_view to_string(WindConditionKind value) noexcept {
    switch (value) {
        case WindConditionKind::calm: return "calm";
        case WindConditionKind::breezy: return "breezy";
        case WindConditionKind::gusty: return "gusty";
        case WindConditionKind::gale: return "gale";
    }
    return "calm";
}

std::string_view to_string(WeatherCycleMatchPeriod value) noexcept {
    switch (value) {
        case WeatherCycleMatchPeriod::first_half: return "first_half";
        case WeatherCycleMatchPeriod::halftime: return "halftime";
        case WeatherCycleMatchPeriod::second_half: return "second_half";
        case WeatherCycleMatchPeriod::extra_time_1: return "extra_time_1";
        case WeatherCycleMatchPeriod::extra_time_2: return "extra_time_2";
        case WeatherCycleMatchPeriod::penalty_shootout: return "penalty_shootout";
    }
    return "first_half";
}

std::string_view to_string(WeatherAmbientSfxCue value) noexcept {
    switch (value) {
        case WeatherAmbientSfxCue::none: return "none";
        case WeatherAmbientSfxCue::light_rain: return "light_rain";
        case WeatherAmbientSfxCue::heavy_rain: return "heavy_rain";
        case WeatherAmbientSfxCue::distant_thunder: return "distant_thunder";
        case WeatherAmbientSfxCue::stadium_wind: return "stadium_wind";
    }
    return "none";
}

std::string_view to_string(WeatherPresetOverride value) noexcept {
    switch (value) {
        case WeatherPresetOverride::none: return "none";
        case WeatherPresetOverride::sunny_afternoon: return "sunny_afternoon";
        case WeatherPresetOverride::golden_dusk: return "golden_dusk";
        case WeatherPresetOverride::night_floodlights: return "night_floodlights";
        case WeatherPresetOverride::light_rain_dusk: return "light_rain_dusk";
        case WeatherPresetOverride::heavy_rain_storm: return "heavy_rain_storm";
        case WeatherPresetOverride::northern_snow: return "northern_snow";
        case WeatherPresetOverride::fog_derby: return "fog_derby";
        case WeatherPresetOverride::afternoon_to_night_rain: return "afternoon_to_night_rain";
    }
    return "none";
}

bool parse_match_time_of_day(std::string_view name, MatchTimeOfDay& out_tod) noexcept {
    if (name == "afternoon") { out_tod = MatchTimeOfDay::afternoon; return true; }
    if (name == "sunset") { out_tod = MatchTimeOfDay::sunset; return true; }
    if (name == "night") { out_tod = MatchTimeOfDay::night; return true; }
    return false;
}

bool parse_broadcast_weather_condition(
    std::string_view name,
    BroadcastWeatherCondition& out_w) noexcept {
    if (name == "clear") { out_w = BroadcastWeatherCondition::clear; return true; }
    if (name == "light_rain") { out_w = BroadcastWeatherCondition::light_rain; return true; }
    if (name == "heavy_rain") { out_w = BroadcastWeatherCondition::heavy_rain; return true; }
    if (name == "snow") { out_w = BroadcastWeatherCondition::snow; return true; }
    if (name == "fog") { out_w = BroadcastWeatherCondition::fog; return true; }
    return false;
}

bool parse_pitch_surface_condition(
    std::string_view name,
    PitchSurfaceCondition& out_pitch) noexcept {
    if (name == "dry") { out_pitch = PitchSurfaceCondition::dry; return true; }
    if (name == "damp") { out_pitch = PitchSurfaceCondition::damp; return true; }
    if (name == "wet") { out_pitch = PitchSurfaceCondition::wet; return true; }
    if (name == "slick") { out_pitch = PitchSurfaceCondition::slick; return true; }
    return false;
}

bool parse_wind_condition_kind(std::string_view name, WindConditionKind& out_wind) noexcept {
    if (name == "calm") { out_wind = WindConditionKind::calm; return true; }
    if (name == "breezy") { out_wind = WindConditionKind::breezy; return true; }
    if (name == "gusty") { out_wind = WindConditionKind::gusty; return true; }
    if (name == "gale") { out_wind = WindConditionKind::gale; return true; }
    return false;
}

bool parse_weather_cycle_match_period(
    std::string_view name,
    WeatherCycleMatchPeriod& out_period) noexcept {
    if (name == "first_half") { out_period = WeatherCycleMatchPeriod::first_half; return true; }
    if (name == "halftime") { out_period = WeatherCycleMatchPeriod::halftime; return true; }
    if (name == "second_half") { out_period = WeatherCycleMatchPeriod::second_half; return true; }
    if (name == "extra_time_1") { out_period = WeatherCycleMatchPeriod::extra_time_1; return true; }
    if (name == "extra_time_2") { out_period = WeatherCycleMatchPeriod::extra_time_2; return true; }
    if (name == "penalty_shootout") { out_period = WeatherCycleMatchPeriod::penalty_shootout; return true; }
    return false;
}

bool parse_weather_preset_override(
    std::string_view name,
    WeatherPresetOverride& out_preset) noexcept {
    if (name == "none") { out_preset = WeatherPresetOverride::none; return true; }
    if (name == "sunny_afternoon") { out_preset = WeatherPresetOverride::sunny_afternoon; return true; }
    if (name == "golden_dusk") { out_preset = WeatherPresetOverride::golden_dusk; return true; }
    if (name == "night_floodlights") { out_preset = WeatherPresetOverride::night_floodlights; return true; }
    if (name == "light_rain_dusk") { out_preset = WeatherPresetOverride::light_rain_dusk; return true; }
    if (name == "heavy_rain_storm") { out_preset = WeatherPresetOverride::heavy_rain_storm; return true; }
    if (name == "northern_snow") { out_preset = WeatherPresetOverride::northern_snow; return true; }
    if (name == "fog_derby") { out_preset = WeatherPresetOverride::fog_derby; return true; }
    if (name == "afternoon_to_night_rain") { out_preset = WeatherPresetOverride::afternoon_to_night_rain; return true; }
    return false;
}

bool parse_classic_weather_mod_json(
    std::string_view json_utf8,
    ClassicWeatherModPackConfig& out_config,
    std::string* error_out) {
    auto fail = [error_out](const std::string& msg) -> bool {
        if (error_out != nullptr) {
            *error_out = msg;
        }
        return false;
    };

    if (json_utf8.empty() || json_utf8.size() > kMaxWeatherModJsonBytes) {
        return fail("weather mod JSON is empty or exceeds 65536 bytes");
    }
    if (!is_valid_utf8(json_utf8)) {
        return fail("weather mod JSON is not valid UTF-8");
    }

    WeatherJsonCursor cur(json_utf8);
    std::string err;
    if (!cur.consume('{')) {
        return fail("expected root JSON object");
    }

    ClassicWeatherModPackConfig tmp{};
    if (!cur.consume('}')) {
        while (true) {
            std::string key;
            if (!cur.parse_string(key, err)) {
                return fail(err);
            }
            if (!cur.consume(':')) {
                return fail("expected ':' after root key");
            }
            if (key == "pack_id") {
                if (!cur.parse_string(tmp.pack_id, err)) {
                    return fail(err);
                }
            } else if (key == "overrides" || key == "stages") {
                if (!cur.consume('[')) {
                    return fail("expected array for overrides/stages");
                }
                if (!cur.consume(']')) {
                    while (true) {
                        if (tmp.overrides.size() >= kWeatherCycleStageCount + 1u) {
                            return fail("too many weather overrides (max 35)");
                        }
                        ClassicWeatherStageOverride entry{};
                        if (!parse_stage_override_obj(cur, entry, err)) {
                            return fail(err);
                        }
                        tmp.overrides.push_back(std::move(entry));
                        if (cur.consume(']')) {
                            break;
                        }
                        if (!cur.consume(',')) {
                            return fail("expected ',' or ']' in overrides array");
                        }
                    }
                }
            } else {
                return fail("unknown root weather mod field: " + key);
            }

            if (cur.consume('}')) {
                break;
            }
            if (!cur.consume(',')) {
                return fail("expected ',' or '}' in root object");
            }
        }
    }

    if (!cur.eof()) {
        return fail("unexpected trailing data after weather mod JSON");
    }

    out_config = std::move(tmp);
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

std::string serialize_classic_weather_mod_json(const ClassicWeatherModPackConfig& config) {
    std::string out;
    out.reserve(256u + config.overrides.size() * 192u);
    out += "{\"pack_id\":";
    out += json_escape(config.pack_id);
    out += ",\"overrides\":[";
    for (std::size_t i = 0u; i < config.overrides.size(); ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const auto& e = config.overrides[i];
        out += "{\"stage\":";
        append_json_int(out, e.stage);
        if (e.kickoff_time_of_day) {
            out += ",\"kickoff_time_of_day\":";
            out += json_escape(to_string(*e.kickoff_time_of_day));
        }
        if (e.target_time_of_day) {
            out += ",\"target_time_of_day\":";
            out += json_escape(to_string(*e.target_time_of_day));
        }
        if (e.kickoff_weather) {
            out += ",\"kickoff_weather\":";
            out += json_escape(to_string(*e.kickoff_weather));
        }
        if (e.mid_match_weather) {
            out += ",\"mid_match_weather\":";
            out += json_escape(to_string(*e.mid_match_weather));
        }
        if (e.pitch_condition) {
            out += ",\"pitch_condition\":";
            out += json_escape(to_string(*e.pitch_condition));
        }
        if (e.mid_match_pitch_condition) {
            out += ",\"mid_match_pitch_condition\":";
            out += json_escape(to_string(*e.mid_match_pitch_condition));
        }
        if (e.wind_condition) {
            out += ",\"wind_condition\":";
            out += json_escape(to_string(*e.wind_condition));
        }
        if (e.wind_speed_kmh) {
            out += ",\"wind_speed_kmh\":";
            append_json_int(out, *e.wind_speed_kmh);
        }
        if (e.wind_dir_deg) {
            out += ",\"wind_dir_deg\":";
            append_json_int(out, *e.wind_dir_deg);
        }
        if (e.temperature_celsius) {
            out += ",\"temperature_celsius\":";
            append_json_int(out, *e.temperature_celsius);
        }
        if (e.humidity_pct) {
            out += ",\"humidity_pct\":";
            append_json_int(out, *e.humidity_pct);
        }
        if (e.rain_probability_pct) {
            out += ",\"rain_probability_pct\":";
            append_json_int(out, *e.rain_probability_pct);
        }
        if (e.has_mid_match_transition) {
            out += ",\"has_mid_match_transition\":";
            out += (*e.has_mid_match_transition ? "true" : "false");
        }
        if (e.transition_period) {
            out += ",\"transition_period\":";
            out += json_escape(to_string(*e.transition_period));
        }
        if (e.transition_period_progress) {
            out += ",\"transition_period_progress\":";
            append_json_float(out, *e.transition_period_progress);
        }
        if (e.venue) {
            out += ",\"venue\":{\"en\":";
            out += json_escape(e.venue->en);
            out += ",\"ar\":";
            out += json_escape(e.venue->ar);
            out += ",\"ja\":";
            out += json_escape(e.venue->ja);
            out += "}";
        }
        if (e.transition_note) {
            out += ",\"transition_note\":{\"en\":";
            out += json_escape(e.transition_note->en);
            out += ",\"ar\":";
            out += json_escape(e.transition_note->ar);
            out += ",\"ja\":";
            out += json_escape(e.transition_note->ja);
            out += "}";
        }
        out.push_back('}');
    }
    out += "]}";
    return out;
}

ClassicMatchWeatherForecast build_classic_match_weather_forecast(
    std::uint8_t stage,
    std::uint32_t seed,
    WeatherPresetOverride preset_override,
    const ClassicWeatherModPackConfig* mod_config) noexcept {
    const std::uint8_t clamped_stage = clamp_stage(stage);
    const StageWeatherSeed& base = kStageWeatherSeeds[static_cast<std::size_t>(clamped_stage - 1u)];

    ClassicMatchWeatherForecast out{};
    out.stage = clamped_stage;
    out.seed = seed;
    out.preset_override = preset_override;

    if (preset_override != WeatherPresetOverride::none) {
        switch (preset_override) {
            case WeatherPresetOverride::sunny_afternoon:
                out.kickoff_time_of_day = MatchTimeOfDay::afternoon;
                out.target_time_of_day = MatchTimeOfDay::sunset;
                out.kickoff_weather = BroadcastWeatherCondition::clear;
                out.mid_match_weather = BroadcastWeatherCondition::clear;
                out.pitch_condition = PitchSurfaceCondition::dry;
                out.mid_match_pitch_condition = PitchSurfaceCondition::dry;
                out.wind_condition = WindConditionKind::calm;
                out.wind_speed_kmh = 7u;
                out.wind_dir_deg = 220;
                out.temperature_celsius = 25;
                out.humidity_pct = 44u;
                out.rain_probability_pct = 5u;
                out.has_mid_match_transition = false;
                break;
            case WeatherPresetOverride::golden_dusk:
                out.kickoff_time_of_day = MatchTimeOfDay::sunset;
                out.target_time_of_day = MatchTimeOfDay::night;
                out.kickoff_weather = BroadcastWeatherCondition::clear;
                out.mid_match_weather = BroadcastWeatherCondition::clear;
                out.pitch_condition = PitchSurfaceCondition::dry;
                out.mid_match_pitch_condition = PitchSurfaceCondition::dry;
                out.wind_condition = WindConditionKind::breezy;
                out.wind_speed_kmh = 14u;
                out.wind_dir_deg = 250;
                out.temperature_celsius = 20;
                out.humidity_pct = 54u;
                out.rain_probability_pct = 15u;
                out.has_mid_match_transition = false;
                break;
            case WeatherPresetOverride::night_floodlights:
                out.kickoff_time_of_day = MatchTimeOfDay::night;
                out.target_time_of_day = MatchTimeOfDay::night;
                out.kickoff_weather = BroadcastWeatherCondition::clear;
                out.mid_match_weather = BroadcastWeatherCondition::clear;
                out.pitch_condition = PitchSurfaceCondition::dry;
                out.mid_match_pitch_condition = PitchSurfaceCondition::dry;
                out.wind_condition = WindConditionKind::breezy;
                out.wind_speed_kmh = 12u;
                out.wind_dir_deg = 200;
                out.temperature_celsius = 16;
                out.humidity_pct = 58u;
                out.rain_probability_pct = 10u;
                out.has_mid_match_transition = false;
                break;
            case WeatherPresetOverride::light_rain_dusk:
                out.kickoff_time_of_day = MatchTimeOfDay::sunset;
                out.target_time_of_day = MatchTimeOfDay::night;
                out.kickoff_weather = BroadcastWeatherCondition::light_rain;
                out.mid_match_weather = BroadcastWeatherCondition::light_rain;
                out.pitch_condition = PitchSurfaceCondition::wet;
                out.mid_match_pitch_condition = PitchSurfaceCondition::wet;
                out.wind_condition = WindConditionKind::gusty;
                out.wind_speed_kmh = 24u;
                out.wind_dir_deg = 270;
                out.temperature_celsius = 17;
                out.humidity_pct = 86u;
                out.rain_probability_pct = 85u;
                out.has_mid_match_transition = false;
                break;
            case WeatherPresetOverride::heavy_rain_storm:
                out.kickoff_time_of_day = MatchTimeOfDay::night;
                out.target_time_of_day = MatchTimeOfDay::night;
                out.kickoff_weather = BroadcastWeatherCondition::heavy_rain;
                out.mid_match_weather = BroadcastWeatherCondition::heavy_rain;
                out.pitch_condition = PitchSurfaceCondition::slick;
                out.mid_match_pitch_condition = PitchSurfaceCondition::slick;
                out.wind_condition = WindConditionKind::gale;
                out.wind_speed_kmh = 40u;
                out.wind_dir_deg = 295;
                out.temperature_celsius = 14;
                out.humidity_pct = 96u;
                out.rain_probability_pct = 95u;
                out.has_mid_match_transition = false;
                break;
            case WeatherPresetOverride::northern_snow:
                out.kickoff_time_of_day = MatchTimeOfDay::afternoon;
                out.target_time_of_day = MatchTimeOfDay::sunset;
                out.kickoff_weather = BroadcastWeatherCondition::snow;
                out.mid_match_weather = BroadcastWeatherCondition::snow;
                out.pitch_condition = PitchSurfaceCondition::slick;
                out.mid_match_pitch_condition = PitchSurfaceCondition::slick;
                out.wind_condition = WindConditionKind::gale;
                out.wind_speed_kmh = 36u;
                out.wind_dir_deg = 345;
                out.temperature_celsius = -1;
                out.humidity_pct = 82u;
                out.rain_probability_pct = 75u;
                out.has_mid_match_transition = false;
                break;
            case WeatherPresetOverride::fog_derby:
                out.kickoff_time_of_day = MatchTimeOfDay::sunset;
                out.target_time_of_day = MatchTimeOfDay::night;
                out.kickoff_weather = BroadcastWeatherCondition::fog;
                out.mid_match_weather = BroadcastWeatherCondition::fog;
                out.pitch_condition = PitchSurfaceCondition::damp;
                out.mid_match_pitch_condition = PitchSurfaceCondition::damp;
                out.wind_condition = WindConditionKind::calm;
                out.wind_speed_kmh = 9u;
                out.wind_dir_deg = 120;
                out.temperature_celsius = 14;
                out.humidity_pct = 90u;
                out.rain_probability_pct = 30u;
                out.has_mid_match_transition = false;
                break;
            case WeatherPresetOverride::afternoon_to_night_rain:
                out.kickoff_time_of_day = MatchTimeOfDay::afternoon;
                out.target_time_of_day = MatchTimeOfDay::night;
                out.kickoff_weather = BroadcastWeatherCondition::clear;
                out.mid_match_weather = BroadcastWeatherCondition::heavy_rain;
                out.pitch_condition = PitchSurfaceCondition::dry;
                out.mid_match_pitch_condition = PitchSurfaceCondition::slick;
                out.wind_condition = WindConditionKind::gusty;
                out.wind_speed_kmh = 26u;
                out.wind_dir_deg = 285;
                out.temperature_celsius = 20;
                out.humidity_pct = 78u;
                out.rain_probability_pct = 80u;
                out.has_mid_match_transition = true;
                out.transition_period = WeatherCycleMatchPeriod::second_half;
                out.transition_period_progress = 0.20f;
                break;
            case WeatherPresetOverride::none:
                break;
        }
        return out;
    }

    out.kickoff_time_of_day = base.kickoff_tod;
    out.target_time_of_day = base.target_tod;
    out.kickoff_weather = base.kickoff_weather;
    out.mid_match_weather = base.mid_match_weather;
    out.has_mid_match_transition = base.has_transition;
    out.transition_period = base.transition_period;
    out.transition_period_progress = base.transition_progress;
    out.pitch_condition = base.pitch;
    out.mid_match_pitch_condition = base.mid_pitch;
    out.wind_condition = base.wind;
    out.wind_speed_kmh = base.wind_kmh;
    out.wind_dir_deg = base.wind_deg;
    out.temperature_celsius = base.temp_c;
    out.humidity_pct = base.humidity_pct;
    out.rain_probability_pct = base.rain_prob_pct;

    if (seed != 0u) {
        const std::uint32_t h = mix_seed32(seed ^ (static_cast<std::uint32_t>(clamped_stage) * 0x9e3779b9u));
        const std::uint32_t tod_pick = h & 3u;
        if (tod_pick == 0u) {
            out.kickoff_time_of_day = MatchTimeOfDay::afternoon;
            out.target_time_of_day = MatchTimeOfDay::sunset;
        } else if (tod_pick == 1u) {
            out.kickoff_time_of_day = MatchTimeOfDay::afternoon;
            out.target_time_of_day = MatchTimeOfDay::night;
        } else if (tod_pick == 2u) {
            out.kickoff_time_of_day = MatchTimeOfDay::sunset;
            out.target_time_of_day = MatchTimeOfDay::night;
        } else {
            out.kickoff_time_of_day = MatchTimeOfDay::night;
            out.target_time_of_day = MatchTimeOfDay::night;
        }

        const std::uint32_t w_roll = (h >> 4u) % 10u;
        if (w_roll < 4u) {
            out.kickoff_weather = BroadcastWeatherCondition::clear;
            out.mid_match_weather = BroadcastWeatherCondition::clear;
            out.has_mid_match_transition = false;
        } else if (w_roll < 6u) {
            out.kickoff_weather = BroadcastWeatherCondition::clear;
            out.mid_match_weather = BroadcastWeatherCondition::light_rain;
            out.has_mid_match_transition = true;
            out.transition_period = WeatherCycleMatchPeriod::second_half;
            out.transition_period_progress = 0.25f;
        } else if (w_roll == 6u) {
            out.kickoff_weather = BroadcastWeatherCondition::light_rain;
            out.mid_match_weather = BroadcastWeatherCondition::heavy_rain;
            out.has_mid_match_transition = true;
            out.transition_period = WeatherCycleMatchPeriod::second_half;
            out.transition_period_progress = 0.30f;
        } else if (w_roll == 7u) {
            out.kickoff_weather = BroadcastWeatherCondition::heavy_rain;
            out.mid_match_weather = BroadcastWeatherCondition::heavy_rain;
            out.has_mid_match_transition = false;
        } else if (w_roll == 8u) {
            out.kickoff_weather = BroadcastWeatherCondition::fog;
            out.mid_match_weather = BroadcastWeatherCondition::fog;
            out.has_mid_match_transition = false;
        } else {
            out.kickoff_weather = BroadcastWeatherCondition::snow;
            out.mid_match_weather = BroadcastWeatherCondition::snow;
            out.has_mid_match_transition = false;
        }

        out.pitch_condition = default_pitch_for_weather(out.kickoff_weather);
        out.mid_match_pitch_condition = default_pitch_for_weather(out.mid_match_weather);
        out.wind_speed_kmh = static_cast<std::uint8_t>(5u + ((h >> 12u) % 38u));
        out.wind_condition = default_wind_for_speed(out.wind_speed_kmh);
        out.wind_dir_deg = static_cast<std::int16_t>(((h >> 20u) % 24u) * 15u);
        if (out.kickoff_weather == BroadcastWeatherCondition::snow) {
            out.temperature_celsius = static_cast<std::int8_t>(-2 + static_cast<int>((h >> 24u) % 4u));
        } else {
            out.temperature_celsius = static_cast<std::int8_t>(12 + static_cast<int>((h >> 24u) % 18u));
        }
        out.humidity_pct = static_cast<std::uint8_t>(
            out.kickoff_weather == BroadcastWeatherCondition::clear ? (35u + ((h >> 8u) % 30u))
                                                                  : (72u + ((h >> 8u) % 25u)));
        out.rain_probability_pct = static_cast<std::uint8_t>(
            out.has_mid_match_transition
                ? 75u
                : (out.kickoff_weather == BroadcastWeatherCondition::clear ? 15u : 90u));
    }

    if (const ClassicWeatherStageOverride* ov = find_stage_override(mod_config, clamped_stage)) {
        if (ov->kickoff_time_of_day) out.kickoff_time_of_day = *ov->kickoff_time_of_day;
        if (ov->target_time_of_day) out.target_time_of_day = *ov->target_time_of_day;
        if (ov->kickoff_weather) out.kickoff_weather = *ov->kickoff_weather;
        if (ov->mid_match_weather) out.mid_match_weather = *ov->mid_match_weather;
        if (ov->pitch_condition) {
            out.pitch_condition = *ov->pitch_condition;
        } else if (ov->kickoff_weather) {
            out.pitch_condition = default_pitch_for_weather(out.kickoff_weather);
        }
        if (ov->mid_match_pitch_condition) {
            out.mid_match_pitch_condition = *ov->mid_match_pitch_condition;
        } else if (ov->mid_match_weather) {
            out.mid_match_pitch_condition = default_pitch_for_weather(out.mid_match_weather);
        }
        if (ov->wind_condition) out.wind_condition = *ov->wind_condition;
        if (ov->wind_speed_kmh) {
            out.wind_speed_kmh = *ov->wind_speed_kmh;
            if (!ov->wind_condition) {
                out.wind_condition = default_wind_for_speed(out.wind_speed_kmh);
            }
        }
        if (ov->wind_dir_deg) out.wind_dir_deg = *ov->wind_dir_deg;
        if (ov->temperature_celsius) out.temperature_celsius = *ov->temperature_celsius;
        if (ov->humidity_pct) out.humidity_pct = *ov->humidity_pct;
        if (ov->rain_probability_pct) out.rain_probability_pct = *ov->rain_probability_pct;
        if (ov->has_mid_match_transition) out.has_mid_match_transition = *ov->has_mid_match_transition;
        if (ov->transition_period) out.transition_period = *ov->transition_period;
        if (ov->transition_period_progress) {
            out.transition_period_progress = clamp01(*ov->transition_period_progress);
        }
    }

    return out;
}

ClassicWeatherReportCardView build_classic_weather_report_card(
    const ClassicMatchWeatherForecast& forecast,
    ClassicLanguage language,
    const ClassicWeatherPhysicsConfig& physics_config,
    const ClassicWeatherModPackConfig* mod_config) {
    const std::uint8_t stg = clamp_stage(forecast.stage);
    const StageWeatherSeed& stage_seed = kStageWeatherSeeds[static_cast<std::size_t>(stg - 1u)];
    const ClassicWeatherStageOverride* ov = find_stage_override(mod_config, stg);
    const bool rtl = is_classic_rtl(language);

    ClassicWeatherReportCardView card{};
    card.language = language;
    card.right_to_left = rtl;
    card.stage = stg;
    card.kickoff_time_of_day = forecast.kickoff_time_of_day;
    card.kickoff_weather = forecast.kickoff_weather;
    card.mid_match_weather = forecast.mid_match_weather;
    card.pitch_condition = forecast.pitch_condition;
    card.wind_condition = forecast.wind_condition;
    card.has_mid_match_transition = forecast.has_mid_match_transition;
    card.wet_physics_active = (!physics_config.classic_original && physics_config.enable_weather_physics);

    static constexpr TextTuple kHeaderTuple{
        "PRE-MATCH WEATHER REPORT",
        "نشرة طقس ما قبل المباراة",
        "試合前スタジアム天気予報"
    };
    card.header_title = pick_utf8(language, kHeaderTuple);

    const std::string stage_num = format_int_token(stg, rtl);
    std::string_view venue_name = pick_utf8(language, stage_seed.venue);
    if (ov != nullptr && ov->venue.has_value()) {
        const std::string_view custom_venue = pick_localized_override(*ov->venue, language);
        if (!custom_venue.empty()) {
            venue_name = custom_venue;
        }
    }
    if (language == ClassicLanguage::arabic) {
        card.stadium_stage_line = std::string("المرحلة ") + stage_num + " · ";
        card.stadium_stage_line.append(venue_name);
    } else if (language == ClassicLanguage::japanese) {
        card.stadium_stage_line = std::string("第") + stage_num + "戦・";
        card.stadium_stage_line.append(venue_name);
    } else {
        card.stadium_stage_line = std::string("Stage ") + stage_num + " · ";
        card.stadium_stage_line.append(venue_name);
    }

    const auto tod_idx = std::min<std::size_t>(static_cast<std::size_t>(forecast.kickoff_time_of_day), 2u);
    const auto w_idx = std::min<std::size_t>(static_cast<std::size_t>(forecast.kickoff_weather), 4u);
    const auto p_idx = std::min<std::size_t>(static_cast<std::size_t>(forecast.pitch_condition), 3u);
    const auto wind_idx = std::min<std::size_t>(static_cast<std::size_t>(forecast.wind_condition), 3u);

    const char* tod_str = pick_utf8(language, kTimeOfDayLabels[tod_idx]);
    const char* w_str = pick_utf8(language, kWeatherLabels[w_idx]);
    const char* p_str = pick_utf8(language, kPitchLabels[p_idx]);
    const char* wind_str = pick_utf8(language, kWindLabels[wind_idx]);

    const std::string wind_kmh = format_int_token(forecast.wind_speed_kmh, rtl);
    const std::string temp_tok = format_int_token(forecast.temperature_celsius, rtl);
    const std::string hum_tok = format_int_token(forecast.humidity_pct, rtl);

    if (language == ClassicLanguage::arabic) {
        card.kickoff_time_label = std::string("الانطلاق: ") + tod_str;
        card.weather_label = std::string("الطقس: ") + w_str;
        card.pitch_label = std::string("الأرضية: ") + p_str;
        card.wind_label = std::string("الرياح: ") + wind_str + " (" + wind_kmh + " كم/س)";
        card.temperature_label = temp_tok + "°م · الرطوبة " + hum_tok + wrap_rtl_isolate("%", true);
    } else if (language == ClassicLanguage::japanese) {
        card.kickoff_time_label = std::string("開始: ") + tod_str;
        card.weather_label = std::string("天候: ") + w_str;
        card.pitch_label = std::string("ピッチ: ") + p_str;
        card.wind_label = std::string("風: ") + wind_str + " (" + wind_kmh + " km/h)";
        card.temperature_label = temp_tok + "℃・湿度 " + hum_tok + "%";
    } else {
        card.kickoff_time_label = std::string("Kickoff: ") + tod_str;
        card.weather_label = std::string("Weather: ") + w_str;
        card.pitch_label = std::string("Pitch: ") + p_str;
        card.wind_label = std::string("Wind: ") + wind_str + " (" + wind_kmh + " km/h)";
        card.temperature_label = temp_tok + "°C · Humidity " + hum_tok + "%";
    }

    std::string_view custom_transition{};
    if (ov != nullptr && ov->transition_note.has_value()) {
        custom_transition = pick_localized_override(*ov->transition_note, language);
    }

    if (!custom_transition.empty()) {
        card.transition_forecast.assign(custom_transition);
    } else if (forecast.has_mid_match_transition && forecast.mid_match_weather != forecast.kickoff_weather) {
        const auto per_idx = std::min<std::size_t>(static_cast<std::size_t>(forecast.transition_period), 5u);
        const char* per_str = pick_utf8(language, kPeriodLabels[per_idx]);
        if (forecast.mid_match_weather == BroadcastWeatherCondition::heavy_rain) {
            static constexpr TextTuple kHeavyPrefix{
                "Heavy rain expected in ",
                "من المتوقع هطول أمطار غزيرة في ",
                "に豪雨の予報"
            };
            if (language == ClassicLanguage::japanese) {
                card.transition_forecast = std::string(per_str) + pick_utf8(language, kHeavyPrefix);
            } else {
                card.transition_forecast = std::string(pick_utf8(language, kHeavyPrefix)) + per_str;
            }
        } else if (forecast.mid_match_weather == BroadcastWeatherCondition::light_rain) {
            static constexpr TextTuple kRainPrefix{
                "Rain expected in ",
                "من المتوقع هطول الأمطار في ",
                "に雨の予報"
            };
            if (language == ClassicLanguage::japanese) {
                card.transition_forecast = std::string(per_str) + pick_utf8(language, kRainPrefix);
            } else {
                card.transition_forecast = std::string(pick_utf8(language, kRainPrefix)) + per_str;
            }
        } else if (forecast.mid_match_weather == BroadcastWeatherCondition::fog) {
            static constexpr TextTuple kFogPrefix{
                "Fog expected to roll in during ",
                "من المتوقع تشكّل الضباب في ",
                "に濃霧発生の予報"
            };
            if (language == ClassicLanguage::japanese) {
                card.transition_forecast = std::string(per_str) + pick_utf8(language, kFogPrefix);
            } else {
                card.transition_forecast = std::string(pick_utf8(language, kFogPrefix)) + per_str;
            }
        } else if (forecast.mid_match_weather == BroadcastWeatherCondition::snow) {
            static constexpr TextTuple kSnowPrefix{
                "Snowfall expected in ",
                "من المتوقع تساقط الثلوج في ",
                "に降雪の予報"
            };
            if (language == ClassicLanguage::japanese) {
                card.transition_forecast = std::string(per_str) + pick_utf8(language, kSnowPrefix);
            } else {
                card.transition_forecast = std::string(pick_utf8(language, kSnowPrefix)) + per_str;
            }
        } else {
            static constexpr TextTuple kClearingPrefix{
                "Skies expected to clear in ",
                "من المتوقع صفاء الأجواء في ",
                "に天候回復の予報"
            };
            if (language == ClassicLanguage::japanese) {
                card.transition_forecast = std::string(per_str) + pick_utf8(language, kClearingPrefix);
            } else {
                card.transition_forecast = std::string(pick_utf8(language, kClearingPrefix)) + per_str;
            }
        }
    } else if (forecast.kickoff_time_of_day == MatchTimeOfDay::afternoon &&
               forecast.target_time_of_day != MatchTimeOfDay::afternoon) {
        static constexpr TextTuple kDuskLine{
            "Clear sky · Dusk floodlights by 2nd half",
            "أجواء مستقرة · أضواء الغسق في الشوط الثاني",
            "天候安定・後半より夕暮れ〜ナイター照明"
        };
        card.transition_forecast = pick_utf8(language, kDuskLine);
    } else if (forecast.kickoff_time_of_day == MatchTimeOfDay::sunset &&
               forecast.target_time_of_day == MatchTimeOfDay::night) {
        static constexpr TextTuple kNightLine{
            "Floodlights full on after halftime",
            "إضاءة الملعب الكاملة بعد الاستراحة",
            "ハーフタイム後にフルナイター照明"
        };
        card.transition_forecast = pick_utf8(language, kNightLine);
    } else {
        static constexpr TextTuple kSteadyLine{
            "Steady stadium conditions all match",
            "استقرار متوقع في الأجواء طوال المباراة",
            "試合終了まで安定したコンディション"
        };
        card.transition_forecast = pick_utf8(language, kSteadyLine);
    }

    if (card.wet_physics_active) {
        static constexpr TextTuple kPhysicsOn{
            "Wet-Pitch Physics: Enabled",
            "فيزياء الملعب الرطب: مفعّلة",
            "ウェットピッチ物理: 有効"
        };
        card.physics_badge = pick_utf8(language, kPhysicsOn);
    } else {
        static constexpr TextTuple kPhysicsOff{
            "Classic Purity: Pitch Physics Off",
            "النقاء الكلاسيكي: الفيزياء الأصلية",
            "クラシック純粋モード: 天候物理OFF"
        };
        card.physics_badge = pick_utf8(language, kPhysicsOff);
    }

    card.summary_line = card.kickoff_time_label + " · " + card.weather_label +
                        " · " + card.pitch_label + " · " + card.transition_forecast;
    return card;
}

ClassicMatchWeatherCycleEvaluator::ClassicMatchWeatherCycleEvaluator() noexcept
    : forecast_(build_classic_match_weather_forecast(1u)) {}

ClassicMatchWeatherCycleEvaluator::ClassicMatchWeatherCycleEvaluator(
    const ClassicMatchWeatherForecast& forecast) noexcept
    : forecast_(forecast) {
    forecast_.stage = clamp_stage(forecast_.stage);
}

void ClassicMatchWeatherCycleEvaluator::set_forecast(
    const ClassicMatchWeatherForecast& forecast) noexcept {
    forecast_ = forecast;
    forecast_.stage = clamp_stage(forecast_.stage);
}

ClassicWeatherCycleSample ClassicMatchWeatherCycleEvaluator::evaluate(
    WeatherCycleMatchPeriod period,
    float period_progress) const noexcept {
    return evaluate_weather_cycle(forecast_, period, period_progress);
}

ClassicWeatherCycleSample ClassicMatchWeatherCycleEvaluator::evaluate(
    ClassicMatchPeriod period,
    float period_progress) const noexcept {
    return evaluate_weather_cycle(forecast_, to_weather_cycle_period(period), period_progress);
}

ClassicWeatherCycleSample evaluate_weather_cycle(
    const ClassicMatchWeatherForecast& forecast,
    WeatherCycleMatchPeriod period,
    float period_progress) noexcept {
    const float safe_p = clamp01(period_progress);
    const float gp = map_period_to_global(period, safe_p);

    ClassicWeatherCycleSample out{};
    out.period = period;
    out.period_progress = safe_p;
    out.global_match_progress = gp;

    // 1. Evaluate continuous Time-of-Day curve (Afternoon -> Golden Dusk -> Night Floodlights).
    MatchTimeOfDay tod_from = forecast.kickoff_time_of_day;
    MatchTimeOfDay tod_to = forecast.kickoff_time_of_day;
    float tod_alpha = 0.0f;

    if (forecast.kickoff_time_of_day == MatchTimeOfDay::afternoon) {
        if (forecast.target_time_of_day == MatchTimeOfDay::afternoon) {
            if (gp >= 0.78f) {
                tod_from = MatchTimeOfDay::afternoon;
                tod_to = MatchTimeOfDay::sunset;
                tod_alpha = smoothstep01((gp - 0.78f) / 0.16f);
            }
        } else {
            const float night_start = (forecast.target_time_of_day == MatchTimeOfDay::night) ? 0.48f : 0.76f;
            const float night_end = (forecast.target_time_of_day == MatchTimeOfDay::night) ? 0.78f : 0.92f;
            if (gp < 0.16f) {
                tod_from = MatchTimeOfDay::afternoon;
                tod_to = MatchTimeOfDay::afternoon;
                tod_alpha = 0.0f;
            } else if (gp < 0.38f) {
                tod_from = MatchTimeOfDay::afternoon;
                tod_to = MatchTimeOfDay::sunset;
                tod_alpha = smoothstep01((gp - 0.16f) / 0.22f);
            } else if (gp < night_start) {
                tod_from = MatchTimeOfDay::sunset;
                tod_to = MatchTimeOfDay::sunset;
                tod_alpha = 0.0f;
            } else if (gp < night_end) {
                tod_from = MatchTimeOfDay::sunset;
                tod_to = MatchTimeOfDay::night;
                tod_alpha = smoothstep01((gp - night_start) / (night_end - night_start));
            } else {
                tod_from = MatchTimeOfDay::night;
                tod_to = MatchTimeOfDay::night;
                tod_alpha = 0.0f;
            }
        }
    } else if (forecast.kickoff_time_of_day == MatchTimeOfDay::sunset) {
        if (gp < 0.30f) {
            tod_from = MatchTimeOfDay::sunset;
            tod_to = MatchTimeOfDay::sunset;
            tod_alpha = 0.0f;
        } else if (gp < 0.68f) {
            tod_from = MatchTimeOfDay::sunset;
            tod_to = MatchTimeOfDay::night;
            tod_alpha = smoothstep01((gp - 0.30f) / 0.38f);
        } else {
            tod_from = MatchTimeOfDay::night;
            tod_to = MatchTimeOfDay::night;
            tod_alpha = 0.0f;
        }
    } else {
        tod_from = MatchTimeOfDay::night;
        tod_to = MatchTimeOfDay::night;
        tod_alpha = 0.0f;
    }

    out.active_time_of_day = (tod_alpha >= 0.5f) ? tod_to : tod_from;

    // 2. Evaluate optional mid-match weather roll-in.
    float weather_alpha = 0.0f;
    if (forecast.has_mid_match_transition &&
        forecast.mid_match_weather != forecast.kickoff_weather) {
        const float start_gp = map_period_to_global(
            forecast.transition_period, forecast.transition_period_progress);
        constexpr float kRollInSpan = 0.14f;
        if (gp <= start_gp) {
            weather_alpha = 0.0f;
        } else if (gp >= start_gp + kRollInSpan) {
            weather_alpha = 1.0f;
        } else {
            weather_alpha = smoothstep01((gp - start_gp) / kRollInSpan);
        }
    }
    out.weather_transition_alpha = weather_alpha;

    const bool use_mid = (weather_alpha >= 0.5f) && forecast.has_mid_match_transition;
    out.active_weather_condition = use_mid ? forecast.mid_match_weather : forecast.kickoff_weather;
    out.active_pitch_condition = use_mid ? forecast.mid_match_pitch_condition : forecast.pitch_condition;

    // 3. Resolve current/next StadiumWeatherKind, AmbientLightRigPresetId, and crossfade_alpha.
    const bool weather_transitioning =
        forecast.has_mid_match_transition &&
        forecast.mid_match_weather != forecast.kickoff_weather &&
        weather_alpha > 0.0f && weather_alpha < 1.0f;

    if (weather_transitioning) {
        out.current_weather = stadium_weather_for(out.active_time_of_day, forecast.kickoff_weather);
        out.next_weather = stadium_weather_for(out.active_time_of_day, forecast.mid_match_weather);
        out.current_light_rig = light_rig_for(out.active_time_of_day, forecast.kickoff_weather);
        out.next_light_rig = light_rig_for(out.active_time_of_day, forecast.mid_match_weather);
        out.crossfade_alpha = weather_alpha;
    } else if (tod_from != tod_to && tod_alpha > 0.0f && tod_alpha < 1.0f) {
        out.current_weather = stadium_weather_for(tod_from, out.active_weather_condition);
        out.next_weather = stadium_weather_for(tod_to, out.active_weather_condition);
        out.current_light_rig = light_rig_for(tod_from, out.active_weather_condition);
        out.next_light_rig = light_rig_for(tod_to, out.active_weather_condition);
        out.crossfade_alpha = tod_alpha;
    } else {
        const MatchTimeOfDay steady_tod = (tod_alpha >= 0.5f) ? tod_to : tod_from;
        out.current_weather = stadium_weather_for(steady_tod, out.active_weather_condition);
        out.next_weather = out.current_weather;
        out.current_light_rig = light_rig_for(steady_tod, out.active_weather_condition);
        out.next_light_rig = out.current_light_rig;
        out.crossfade_alpha = 0.0f;
    }

    out.effective_weather = (out.crossfade_alpha >= 0.5f) ? out.next_weather : out.current_weather;

    const AmbientLightRigPreset rig_a = make_ambient_light_rig_preset(out.current_light_rig);
    const AmbientLightRigPreset rig_b = make_ambient_light_rig_preset(out.next_light_rig);
    out.blended_light_rig = interpolate_ambient_light_rig(rig_a, rig_b, out.crossfade_alpha);

    // 4. Precipitation, fog, floodlight strength, and wind vector.
    const float precip_a = precipitation_for_weather(forecast.kickoff_weather);
    const float precip_b = forecast.has_mid_match_transition
        ? precipitation_for_weather(forecast.mid_match_weather)
        : precip_a;
    out.precipitation_intensity = precip_a + (precip_b - precip_a) * weather_alpha;

    const float fog_a = fog_density_for_weather(forecast.kickoff_weather);
    const float fog_b = forecast.has_mid_match_transition
        ? fog_density_for_weather(forecast.mid_match_weather)
        : fog_a;
    out.fog_density = fog_a + (fog_b - fog_a) * weather_alpha;

    const float fl_a = base_floodlight_for_tod(tod_from);
    const float fl_b = base_floodlight_for_tod(tod_to);
    float floodlight = fl_a + (fl_b - fl_a) * tod_alpha;
    if (out.active_weather_condition != BroadcastWeatherCondition::clear) {
        floodlight = std::max(floodlight, 0.25f);
    }
    if (gp >= 0.78f) {
        floodlight = std::min(1.0f, floodlight + 0.08f);
    }
    out.floodlight_strength = clamp01(floodlight);

    constexpr float kDegToRad = 0.01745329251994329577f;
    const float rad = static_cast<float>(forecast.wind_dir_deg) * kDegToRad;
    const float speed = static_cast<float>(forecast.wind_speed_kmh) * 1.5f;
    out.wind_x = std::cos(rad) * speed;
    out.wind_y = std::sin(rad) * speed;

    // 5. Ambient SFX cue selection.
    if (out.precipitation_intensity >= 0.72f &&
        out.active_weather_condition == BroadcastWeatherCondition::heavy_rain) {
        if (forecast.wind_condition >= WindConditionKind::gusty && gp >= 0.52f && gp <= 0.85f) {
            out.ambient_sfx_cue = WeatherAmbientSfxCue::distant_thunder;
        } else {
            out.ambient_sfx_cue = WeatherAmbientSfxCue::heavy_rain;
        }
    } else if (out.precipitation_intensity >= 0.20f &&
               (out.active_weather_condition == BroadcastWeatherCondition::light_rain ||
                out.active_weather_condition == BroadcastWeatherCondition::heavy_rain)) {
        out.ambient_sfx_cue = WeatherAmbientSfxCue::light_rain;
    } else if (forecast.wind_condition >= WindConditionKind::gusty ||
               (out.active_weather_condition == BroadcastWeatherCondition::snow &&
                forecast.wind_condition >= WindConditionKind::breezy)) {
        out.ambient_sfx_cue = WeatherAmbientSfxCue::stadium_wind;
    } else {
        out.ambient_sfx_cue = WeatherAmbientSfxCue::none;
    }

    return out;
}

void apply_weather_cycle_to_ecs(
    PresentationEcsWorld& ecs,
    const ClassicWeatherCycleSample& sample,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx) {
        (void)ecs.apply_weather_effect(StadiumWeatherKind::clear, 0.0f, false);
        ecs.reset_ambient_light_rig();
        return;
    }
    (void)ecs.apply_weather_effect(
        sample.effective_weather, sample.precipitation_intensity, true);
    EnvironmentLightingState env{};
    env.ambient_r = sample.blended_light_rig.ambient_r;
    env.ambient_g = sample.blended_light_rig.ambient_g;
    env.ambient_b = sample.blended_light_rig.ambient_b;
    env.ambient_intensity = sample.blended_light_rig.ambient_intensity;
    env.desaturate = sample.blended_light_rig.desaturate;
    env.vignette_boost = sample.blended_light_rig.vignette_boost;
    ecs.apply_environment_lighting(
        env, true, sample.current_light_rig, 0u, true);
}

ClassicWeatherPhysicsModifiers evaluate_weather_physics_modifiers(
    const ClassicWeatherCycleSample& sample,
    const ClassicWeatherPhysicsConfig& config) noexcept {
    ClassicWeatherPhysicsModifiers out{};
    out.pitch_condition = sample.active_pitch_condition;
    out.weather = sample.active_weather_condition;

    // Classic 1990 NES 6502 purity gate: NEVER alter physics when classic_original
    // is true or opt-in weather physics is disabled.
    if (config.classic_original || !config.enable_weather_physics) {
        out.active = false;
        out.ball_friction_q12 = kWeatherPhysicsIdentityQ12;
        out.pass_drag_q12 = kWeatherPhysicsIdentityQ12;
        out.stamina_drain_q12 = kWeatherPhysicsIdentityQ12;
        out.keeper_slip_penalty = 0;
        return out;
    }

    out.active = true;
    std::int32_t friction = kWeatherPhysicsIdentityQ12;
    std::int32_t pass_drag = kWeatherPhysicsIdentityQ12;
    std::int32_t stamina_drain = kWeatherPhysicsIdentityQ12;
    std::int32_t keeper_slip = 0;

    switch (sample.active_pitch_condition) {
        case PitchSurfaceCondition::dry:
            break;
        case PitchSurfaceCondition::damp:
            friction = 3768;
            pass_drag = 4260;
            stamina_drain = 4260;
            keeper_slip = 4;
            break;
        case PitchSurfaceCondition::wet:
            friction = 3318;
            pass_drag = 4669;
            stamina_drain = 4669;
            keeper_slip = 10;
            break;
        case PitchSurfaceCondition::slick:
            friction = 2826;
            pass_drag = 5079;
            stamina_drain = 5079;
            keeper_slip = 16;
            break;
    }

    switch (sample.active_weather_condition) {
        case BroadcastWeatherCondition::clear:
            break;
        case BroadcastWeatherCondition::light_rain:
            pass_drag += 128;
            stamina_drain += 80;
            keeper_slip += 1;
            break;
        case BroadcastWeatherCondition::heavy_rain:
            pass_drag += 256;
            stamina_drain += 200;
            keeper_slip += 3;
            break;
        case BroadcastWeatherCondition::snow:
            friction += 480;
            pass_drag += 320;
            stamina_drain += 360;
            keeper_slip += 2;
            break;
        case BroadcastWeatherCondition::fog:
            pass_drag += 64;
            stamina_drain += 64;
            keeper_slip += 1;
            break;
    }

    out.ball_friction_q12 = std::clamp(
        friction, kMinWeatherBallFrictionQ12, kMaxWeatherBallFrictionQ12);
    out.pass_drag_q12 = std::clamp(
        pass_drag, kMinWeatherPassDragQ12, kMaxWeatherPassDragQ12);
    out.stamina_drain_q12 = std::clamp(
        stamina_drain, kMinWeatherStaminaDrainQ12, kMaxWeatherStaminaDrainQ12);
    out.keeper_slip_penalty = std::clamp(
        keeper_slip, kMinWeatherKeeperSlipPenalty, kMaxWeatherKeeperSlipPenalty);
    return out;
}

std::int32_t apply_weather_q12_scale(std::int32_t value, std::int32_t q12_scale) noexcept {
    if (q12_scale == kWeatherPhysicsIdentityQ12) {
        return value;
    }
    const std::int64_t scaled = static_cast<std::int64_t>(value) * static_cast<std::int64_t>(q12_scale);
    const std::int64_t rounded = (scaled >= 0) ? ((scaled + 2048) / 4096) : ((scaled - 2048) / 4096);
    if (rounded > static_cast<std::int64_t>(INT32_MAX)) {
        return INT32_MAX;
    }
    if (rounded < static_cast<std::int64_t>(INT32_MIN)) {
        return INT32_MIN;
    }
    return static_cast<std::int32_t>(rounded);
}

std::string format_weather_report_card_json(const ClassicWeatherReportCardView& card) {
    std::string out;
    out.reserve(512u);
    out += "{\"language\":";
    out += json_escape(
        card.language == ClassicLanguage::arabic ? "ar"
        : (card.language == ClassicLanguage::japanese ? "ja" : "en"));
    out += ",\"right_to_left\":";
    out += (card.right_to_left ? "true" : "false");
    out += ",\"stage\":";
    append_json_int(out, card.stage);
    out += ",\"kickoff_time_of_day\":";
    out += json_escape(to_string(card.kickoff_time_of_day));
    out += ",\"kickoff_weather\":";
    out += json_escape(to_string(card.kickoff_weather));
    out += ",\"mid_match_weather\":";
    out += json_escape(to_string(card.mid_match_weather));
    out += ",\"pitch_condition\":";
    out += json_escape(to_string(card.pitch_condition));
    out += ",\"wind_condition\":";
    out += json_escape(to_string(card.wind_condition));
    out += ",\"has_mid_match_transition\":";
    out += (card.has_mid_match_transition ? "true" : "false");
    out += ",\"wet_physics_active\":";
    out += (card.wet_physics_active ? "true" : "false");
    out += ",\"header_title\":";
    out += json_escape(card.header_title);
    out += ",\"stadium_stage_line\":";
    out += json_escape(card.stadium_stage_line);
    out += ",\"kickoff_time_label\":";
    out += json_escape(card.kickoff_time_label);
    out += ",\"weather_label\":";
    out += json_escape(card.weather_label);
    out += ",\"pitch_label\":";
    out += json_escape(card.pitch_label);
    out += ",\"wind_label\":";
    out += json_escape(card.wind_label);
    out += ",\"temperature_label\":";
    out += json_escape(card.temperature_label);
    out += ",\"transition_forecast\":";
    out += json_escape(card.transition_forecast);
    out += ",\"physics_badge\":";
    out += json_escape(card.physics_badge);
    out += ",\"summary_line\":";
    out += json_escape(card.summary_line);
    out += "}";
    return out;
}

std::string format_weather_cycle_sample_json(
    const ClassicWeatherCycleSample& sample,
    const ClassicWeatherPhysicsModifiers& physics) {
    std::string out;
    out.reserve(512u);
    out += "{\"period\":";
    out += json_escape(to_string(sample.period));
    out += ",\"period_progress\":";
    append_json_float(out, sample.period_progress);
    out += ",\"global_match_progress\":";
    append_json_float(out, sample.global_match_progress);
    out += ",\"active_time_of_day\":";
    out += json_escape(to_string(sample.active_time_of_day));
    out += ",\"active_weather_condition\":";
    out += json_escape(to_string(sample.active_weather_condition));
    out += ",\"active_pitch_condition\":";
    out += json_escape(to_string(sample.active_pitch_condition));
    out += ",\"current_weather\":";
    out += json_escape(stadium_weather_kind_name(sample.current_weather));
    out += ",\"next_weather\":";
    out += json_escape(stadium_weather_kind_name(sample.next_weather));
    out += ",\"effective_weather\":";
    out += json_escape(stadium_weather_kind_name(sample.effective_weather));
    out += ",\"current_light_rig\":";
    out += json_escape(ambient_light_rig_preset_name(sample.current_light_rig));
    out += ",\"next_light_rig\":";
    out += json_escape(ambient_light_rig_preset_name(sample.next_light_rig));
    out += ",\"crossfade_alpha\":";
    append_json_float(out, sample.crossfade_alpha);
    out += ",\"floodlight_strength\":";
    append_json_float(out, sample.floodlight_strength);
    out += ",\"precipitation_intensity\":";
    append_json_float(out, sample.precipitation_intensity);
    out += ",\"ambient_sfx_cue\":";
    out += json_escape(to_string(sample.ambient_sfx_cue));
    out += ",\"physics\":{\"active\":";
    out += (physics.active ? "true" : "false");
    out += ",\"ball_friction_q12\":";
    append_json_int(out, physics.ball_friction_q12);
    out += ",\"pass_drag_q12\":";
    append_json_int(out, physics.pass_drag_q12);
    out += ",\"stamina_drain_q12\":";
    append_json_int(out, physics.stamina_drain_q12);
    out += ",\"keeper_slip_penalty\":";
    append_json_int(out, physics.keeper_slip_penalty);
    out += "}}";
    return out;
}

std::string run_classic_weather_cycle_self_check_json() {
    bool stages_ok = true;
    bool trilingual_ok = true;
    bool day_night_ok = true;
    bool classic_purity_ok = true;
    bool wet_physics_ok = true;
    bool mod_json_ok = true;

    std::uint64_t digest = 14695981039346656037ULL;
    digest = fnv1a_step(digest, "captain.classic.weather_cycle_self_check.v1");

    const ClassicWeatherPhysicsConfig classic_cfg{true, true};
    const ClassicWeatherPhysicsConfig opt_out_cfg{false, false};
    const ClassicWeatherPhysicsConfig enhanced_cfg{false, true};

    for (std::uint8_t s = kWeatherCycleMinStage; s <= kWeatherCycleMaxStage; ++s) {
        const auto f = build_classic_match_weather_forecast(s);
        if (f.stage != s) {
            stages_ok = false;
        }
        digest = fnv1a_step(digest, format_forecast_json_inline(f));

        const auto card_en = build_classic_weather_report_card(f, ClassicLanguage::english, enhanced_cfg);
        const auto card_ar = build_classic_weather_report_card(f, ClassicLanguage::arabic, enhanced_cfg);
        const auto card_ja = build_classic_weather_report_card(f, ClassicLanguage::japanese, enhanced_cfg);
        if (card_en.right_to_left || !card_ar.right_to_left || card_ja.right_to_left ||
            card_en.header_title.empty() || card_ar.header_title.empty() || card_ja.header_title.empty() ||
            !contains_arabic_script(card_ar.summary_line) ||
            !has_balanced_bidi_isolates(card_ar.summary_line) ||
            !contains_japanese_script(card_ja.summary_line)) {
            trilingual_ok = false;
        }

        const ClassicMatchWeatherCycleEvaluator eval(f);
        const auto s_1h = eval.evaluate(WeatherCycleMatchPeriod::first_half, 0.0f);
        const auto s_pk = eval.evaluate(WeatherCycleMatchPeriod::penalty_shootout, 1.0f);
        const auto p_orig = evaluate_weather_physics_modifiers(s_1h, classic_cfg);
        const auto p_off = evaluate_weather_physics_modifiers(s_pk, opt_out_cfg);
        if (!p_orig.is_identity() || !p_off.is_identity()) {
            classic_purity_ok = false;
        }
        const auto p_enh = evaluate_weather_physics_modifiers(s_pk, enhanced_cfg);
        if (!p_enh.active ||
            p_enh.ball_friction_q12 < kMinWeatherBallFrictionQ12 ||
            p_enh.ball_friction_q12 > kMaxWeatherBallFrictionQ12 ||
            p_enh.pass_drag_q12 < kMinWeatherPassDragQ12 ||
            p_enh.pass_drag_q12 > kMaxWeatherPassDragQ12 ||
            p_enh.stamina_drain_q12 < kMinWeatherStaminaDrainQ12 ||
            p_enh.stamina_drain_q12 > kMaxWeatherStaminaDrainQ12 ||
            p_enh.keeper_slip_penalty < kMinWeatherKeeperSlipPenalty ||
            p_enh.keeper_slip_penalty > kMaxWeatherKeeperSlipPenalty) {
            wet_physics_ok = false;
        }
    }

    // Verify Afternoon -> Golden Dusk -> Night Floodlights cycle on Stage 34.
    const auto f34 = build_classic_match_weather_forecast(34u);
    const ClassicMatchWeatherCycleEvaluator eval34(f34);
    const auto early = eval34.evaluate(WeatherCycleMatchPeriod::first_half, 0.10f);
    const auto dusk = eval34.evaluate(WeatherCycleMatchPeriod::halftime, 0.50f);
    const auto night = eval34.evaluate(WeatherCycleMatchPeriod::penalty_shootout, 0.90f);
    if (early.active_time_of_day != MatchTimeOfDay::afternoon ||
        dusk.active_time_of_day != MatchTimeOfDay::sunset ||
        night.active_time_of_day != MatchTimeOfDay::night ||
        !(early.floodlight_strength < dusk.floodlight_strength &&
          dusk.floodlight_strength < night.floodlight_strength)) {
        day_night_ok = false;
    }

    // Verify external mod-pack JSON override parsing & application.
    ClassicWeatherModPackConfig mod_cfg{};
    std::string mod_err;
    const char* sample_mod_json =
        "{\"pack_id\":\"self_check_weather_mod\","
        "\"overrides\":[{\"stage\":1,\"kickoff_time_of_day\":\"sunset\","
        "\"target_time_of_day\":\"night\",\"kickoff_weather\":\"light_rain\","
        "\"pitch_condition\":\"wet\"}]}";
    if (!parse_classic_weather_mod_json(sample_mod_json, mod_cfg, &mod_err)) {
        mod_json_ok = false;
    } else {
        const auto mod_f1 = build_classic_match_weather_forecast(
            1u, 0u, WeatherPresetOverride::none, &mod_cfg);
        if (mod_f1.kickoff_time_of_day != MatchTimeOfDay::sunset ||
            mod_f1.kickoff_weather != BroadcastWeatherCondition::light_rain ||
            mod_f1.pitch_condition != PitchSurfaceCondition::wet) {
            mod_json_ok = false;
        }
    }

    const bool all_ok =
        stages_ok && trilingual_ok && day_night_ok &&
        classic_purity_ok && wet_physics_ok && mod_json_ok;

    static constexpr char kHex[] = "0123456789abcdef";
    std::string digest_hex = "0x";
    for (int b = 15; b >= 0; --b) {
        digest_hex.push_back(kHex[(digest >> (b * 4)) & 0xfu]);
    }

    const auto sample_card_en = build_classic_weather_report_card(
        build_classic_match_weather_forecast(4u), ClassicLanguage::english, enhanced_cfg);
    const auto sample_card_ar = build_classic_weather_report_card(
        build_classic_match_weather_forecast(4u), ClassicLanguage::arabic, enhanced_cfg);
    const auto sample_card_ja = build_classic_weather_report_card(
        build_classic_match_weather_forecast(4u), ClassicLanguage::japanese, enhanced_cfg);
    const auto sample_night = eval34.evaluate(WeatherCycleMatchPeriod::second_half, 0.85f);
    const auto sample_night_phys = evaluate_weather_physics_modifiers(sample_night, classic_cfg);

    std::string out;
    out.reserve(2048u);
    out += "{\"schema\":\"captain.classic.weather_cycle_self_check.v1\",\"all_checks_passed\":";
    out += (all_ok ? "true" : "false");
    out += ",\"stages_checked\":34,\"languages_checked\":3,\"stages_ok\":";
    out += (stages_ok ? "true" : "false");
    out += ",\"trilingual_ok\":";
    out += (trilingual_ok ? "true" : "false");
    out += ",\"day_night_ok\":";
    out += (day_night_ok ? "true" : "false");
    out += ",\"classic_original_identity_verified\":";
    out += (classic_purity_ok ? "true" : "false");
    out += ",\"wet_physics_bounds_verified\":";
    out += (wet_physics_ok ? "true" : "false");
    out += ",\"external_mod_json_verified\":";
    out += (mod_json_ok ? "true" : "false");
    out += ",\"digest\":";
    out += json_escape(digest_hex);
    out += ",\"sample_stage4_cards\":{\"en\":";
    out += format_weather_report_card_json(sample_card_en);
    out += ",\"ar\":";
    out += format_weather_report_card_json(sample_card_ar);
    out += ",\"ja\":";
    out += format_weather_report_card_json(sample_card_ja);
    out += "},\"sample_stage34_night\":";
    out += format_weather_cycle_sample_json(sample_night, sample_night_phys);
    out += "}";
    return out;
}

} // namespace captain
