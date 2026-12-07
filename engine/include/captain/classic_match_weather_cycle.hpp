#pragma once

#include "captain/classic_localization.hpp"
#include "captain/classic_result.hpp"
#include "captain/presentation_ecs.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace captain {

class PresentationEcsWorld;

inline constexpr std::uint8_t kWeatherCycleMinStage = 1u;
inline constexpr std::uint8_t kWeatherCycleMaxStage = 34u;
inline constexpr std::size_t kWeatherCycleStageCount = 34u;
inline constexpr std::size_t kMaxWeatherModJsonBytes = 65536u;

// Q12 fixed-point constants (4096 == 1.000x exact Classic identity).
inline constexpr std::int32_t kWeatherPhysicsIdentityQ12 = 4096;
inline constexpr std::int32_t kMinWeatherBallFrictionQ12 = 2048;
inline constexpr std::int32_t kMaxWeatherBallFrictionQ12 = 6144;
inline constexpr std::int32_t kMinWeatherPassDragQ12 = 3072;
inline constexpr std::int32_t kMaxWeatherPassDragQ12 = 6144;
inline constexpr std::int32_t kMinWeatherStaminaDrainQ12 = 4096;
inline constexpr std::int32_t kMaxWeatherStaminaDrainQ12 = 6144;
inline constexpr std::int32_t kMinWeatherKeeperSlipPenalty = 0;
inline constexpr std::int32_t kMaxWeatherKeeperSlipPenalty = 24;

enum class MatchTimeOfDay : std::uint8_t {
    afternoon = 0u,
    sunset = 1u,
    night = 2u
};

enum class BroadcastWeatherCondition : std::uint8_t {
    clear = 0u,
    light_rain = 1u,
    heavy_rain = 2u,
    snow = 3u,
    fog = 4u
};

enum class PitchSurfaceCondition : std::uint8_t {
    dry = 0u,
    damp = 1u,
    wet = 2u,
    slick = 3u
};

enum class WindConditionKind : std::uint8_t {
    calm = 0u,
    breezy = 1u,
    gusty = 2u,
    gale = 3u
};

enum class WeatherCycleMatchPeriod : std::uint8_t {
    first_half = 0u,
    halftime = 1u,
    second_half = 2u,
    extra_time_1 = 3u,
    extra_time_2 = 4u,
    penalty_shootout = 5u
};

enum class WeatherAmbientSfxCue : std::uint8_t {
    none = 0u,
    light_rain = 1u,
    heavy_rain = 2u,
    distant_thunder = 3u,
    stadium_wind = 4u
};

enum class WeatherPresetOverride : std::uint8_t {
    none = 0u,
    sunny_afternoon = 1u,
    golden_dusk = 2u,
    night_floodlights = 3u,
    light_rain_dusk = 4u,
    heavy_rain_storm = 5u,
    northern_snow = 6u,
    fog_derby = 7u,
    afternoon_to_night_rain = 8u
};

// Maps ClassicMatchPeriod (NES $0027 period index) to WeatherCycleMatchPeriod.
constexpr WeatherCycleMatchPeriod to_weather_cycle_period(ClassicMatchPeriod period) noexcept {
    switch (period) {
        case ClassicMatchPeriod::first_half:
            return WeatherCycleMatchPeriod::first_half;
        case ClassicMatchPeriod::second_half:
            return WeatherCycleMatchPeriod::second_half;
        case ClassicMatchPeriod::extra_first_half:
            return WeatherCycleMatchPeriod::extra_time_1;
        case ClassicMatchPeriod::extra_second_half:
            return WeatherCycleMatchPeriod::extra_time_2;
    }
    return WeatherCycleMatchPeriod::first_half;
}

// Deterministic stage forecast (compact POD, zero allocations).
struct ClassicMatchWeatherForecast {
    std::uint8_t stage = 1u; // 1..34
    std::uint8_t humidity_pct = 45u;
    std::uint8_t rain_probability_pct = 10u;
    std::uint8_t wind_speed_kmh = 6u;
    std::int8_t temperature_celsius = 22;
    MatchTimeOfDay kickoff_time_of_day = MatchTimeOfDay::afternoon;
    MatchTimeOfDay target_time_of_day = MatchTimeOfDay::sunset;
    BroadcastWeatherCondition kickoff_weather = BroadcastWeatherCondition::clear;
    BroadcastWeatherCondition mid_match_weather = BroadcastWeatherCondition::clear;
    PitchSurfaceCondition pitch_condition = PitchSurfaceCondition::dry;
    PitchSurfaceCondition mid_match_pitch_condition = PitchSurfaceCondition::dry;
    WindConditionKind wind_condition = WindConditionKind::calm;
    WeatherCycleMatchPeriod transition_period = WeatherCycleMatchPeriod::second_half;
    WeatherPresetOverride preset_override = WeatherPresetOverride::none;
    bool has_mid_match_transition = false;
    std::int16_t wind_dir_deg = 270;
    std::uint32_t seed = 0u;
    float transition_period_progress = 0.25f;
};

static_assert(std::is_trivially_copyable_v<ClassicMatchWeatherForecast>,
              "ClassicMatchWeatherForecast must remain compact trivially copyable POD");

// External mod-pack / JSON weather override types (author-driven content layer).
// Built-in stage tables act only as minimal default engine-test fixtures; mod packs
// can override any stage 1..34 (or stage == 0 global fallback) via external JSON.
struct ClassicWeatherLocalizedOverride {
    std::string en{};
    std::string ar{};
    std::string ja{};
};

struct ClassicWeatherStageOverride {
    std::uint8_t stage = 0u; // 0 = global fallback; 1..34 = specific stage
    std::optional<MatchTimeOfDay> kickoff_time_of_day{};
    std::optional<MatchTimeOfDay> target_time_of_day{};
    std::optional<BroadcastWeatherCondition> kickoff_weather{};
    std::optional<BroadcastWeatherCondition> mid_match_weather{};
    std::optional<PitchSurfaceCondition> pitch_condition{};
    std::optional<PitchSurfaceCondition> mid_match_pitch_condition{};
    std::optional<WindConditionKind> wind_condition{};
    std::optional<std::uint8_t> wind_speed_kmh{};
    std::optional<std::int16_t> wind_dir_deg{};
    std::optional<std::int8_t> temperature_celsius{};
    std::optional<std::uint8_t> humidity_pct{};
    std::optional<std::uint8_t> rain_probability_pct{};
    std::optional<bool> has_mid_match_transition{};
    std::optional<WeatherCycleMatchPeriod> transition_period{};
    std::optional<float> transition_period_progress{};
    std::optional<ClassicWeatherLocalizedOverride> venue{};
    std::optional<ClassicWeatherLocalizedOverride> transition_note{};
};

struct ClassicWeatherModPackConfig {
    std::string pack_id{};
    std::vector<ClassicWeatherStageOverride> overrides{};
};

// Trilingual (EN / AR RTL / JA) pre-match broadcast weather report card view-model.
struct ClassicWeatherReportCardView {
    ClassicLanguage language = ClassicLanguage::english;
    bool right_to_left = false;
    std::uint8_t stage = 1u;
    MatchTimeOfDay kickoff_time_of_day = MatchTimeOfDay::afternoon;
    BroadcastWeatherCondition kickoff_weather = BroadcastWeatherCondition::clear;
    BroadcastWeatherCondition mid_match_weather = BroadcastWeatherCondition::clear;
    PitchSurfaceCondition pitch_condition = PitchSurfaceCondition::dry;
    WindConditionKind wind_condition = WindConditionKind::calm;
    bool has_mid_match_transition = false;
    bool wet_physics_active = false;

    std::string header_title{};
    std::string stadium_stage_line{};
    std::string kickoff_time_label{};
    std::string weather_label{};
    std::string pitch_label{};
    std::string wind_label{};
    std::string temperature_label{};
    std::string transition_forecast{};
    std::string physics_badge{};
    std::string summary_line{};
};

// Zero-alloc continuous output of ClassicMatchWeatherCycleEvaluator.
struct ClassicWeatherCycleSample {
    WeatherCycleMatchPeriod period = WeatherCycleMatchPeriod::first_half;
    float period_progress = 0.0f;
    float global_match_progress = 0.0f;

    MatchTimeOfDay active_time_of_day = MatchTimeOfDay::afternoon;
    BroadcastWeatherCondition active_weather_condition = BroadcastWeatherCondition::clear;
    PitchSurfaceCondition active_pitch_condition = PitchSurfaceCondition::dry;

    StadiumWeatherKind current_weather = StadiumWeatherKind::clear;
    StadiumWeatherKind next_weather = StadiumWeatherKind::clear;
    StadiumWeatherKind effective_weather = StadiumWeatherKind::clear;

    AmbientLightRigPresetId current_light_rig = AmbientLightRigPresetId::daylight;
    AmbientLightRigPresetId next_light_rig = AmbientLightRigPresetId::daylight;

    float crossfade_alpha = 0.0f;          // smoothstep [0.0f, 1.0f]
    float weather_transition_alpha = 0.0f; // smoothstep [0.0f, 1.0f] for mid-match roll-in
    float floodlight_strength = 0.0f;      // [0.0f, 1.0f]
    float precipitation_intensity = 0.0f;  // [0.0f, 1.0f]
    float fog_density = 0.0f;              // [0.0f, 1.0f]
    float wind_x = 0.0f;
    float wind_y = 0.0f;

    AmbientLightRigPreset blended_light_rig{};
    WeatherAmbientSfxCue ambient_sfx_cue = WeatherAmbientSfxCue::none;
};

static_assert(std::is_trivially_copyable_v<ClassicWeatherCycleSample>,
              "ClassicWeatherCycleSample must remain compact trivially copyable POD");

// Opt-in wet-pitch physics config & bounded Q12 fixed-point modifiers.
// When classic_original == true OR enable_weather_physics == false, modifiers
// MUST remain exact identity (4096/4096/4096/0, active = false).
struct ClassicWeatherPhysicsConfig {
    bool classic_original = true;
    bool enable_weather_physics = false;
};

struct ClassicWeatherPhysicsModifiers {
    bool active = false;
    std::int32_t ball_friction_q12 = kWeatherPhysicsIdentityQ12;
    std::int32_t pass_drag_q12 = kWeatherPhysicsIdentityQ12;
    std::int32_t stamina_drain_q12 = kWeatherPhysicsIdentityQ12;
    std::int32_t keeper_slip_penalty = 0;
    PitchSurfaceCondition pitch_condition = PitchSurfaceCondition::dry;
    BroadcastWeatherCondition weather = BroadcastWeatherCondition::clear;

    constexpr bool is_identity() const noexcept {
        return !active &&
               ball_friction_q12 == kWeatherPhysicsIdentityQ12 &&
               pass_drag_q12 == kWeatherPhysicsIdentityQ12 &&
               stamina_drain_q12 == kWeatherPhysicsIdentityQ12 &&
               keeper_slip_penalty == 0;
    }
};

static_assert(std::is_trivially_copyable_v<ClassicWeatherPhysicsModifiers>,
              "ClassicWeatherPhysicsModifiers must remain trivially copyable POD");

// Zero-alloc continuous Day/Night & Weather Cycle evaluator.
class ClassicMatchWeatherCycleEvaluator {
public:
    ClassicMatchWeatherCycleEvaluator() noexcept;
    explicit ClassicMatchWeatherCycleEvaluator(const ClassicMatchWeatherForecast& forecast) noexcept;

    void set_forecast(const ClassicMatchWeatherForecast& forecast) noexcept;
    const ClassicMatchWeatherForecast& forecast() const noexcept { return forecast_; }

    ClassicWeatherCycleSample evaluate(
        WeatherCycleMatchPeriod period,
        float period_progress) const noexcept;

    ClassicWeatherCycleSample evaluate(
        ClassicMatchPeriod period,
        float period_progress) const noexcept;

private:
    ClassicMatchWeatherForecast forecast_{};
};

// Enum string / parse helpers (out-of-line in .cpp).
std::string_view to_string(MatchTimeOfDay value) noexcept;
std::string_view to_string(BroadcastWeatherCondition value) noexcept;
std::string_view to_string(PitchSurfaceCondition value) noexcept;
std::string_view to_string(WindConditionKind value) noexcept;
std::string_view to_string(WeatherCycleMatchPeriod value) noexcept;
std::string_view to_string(WeatherAmbientSfxCue value) noexcept;
std::string_view to_string(WeatherPresetOverride value) noexcept;

bool parse_match_time_of_day(std::string_view name, MatchTimeOfDay& out_tod) noexcept;
bool parse_broadcast_weather_condition(std::string_view name, BroadcastWeatherCondition& out_w) noexcept;
bool parse_pitch_surface_condition(std::string_view name, PitchSurfaceCondition& out_pitch) noexcept;
bool parse_wind_condition_kind(std::string_view name, WindConditionKind& out_wind) noexcept;
bool parse_weather_cycle_match_period(std::string_view name, WeatherCycleMatchPeriod& out_period) noexcept;
bool parse_weather_preset_override(std::string_view name, WeatherPresetOverride& out_preset) noexcept;

// External JSON / mod-pack parser & serializer (atomic on error: out_config untouched).
bool parse_classic_weather_mod_json(
    std::string_view json_utf8,
    ClassicWeatherModPackConfig& out_config,
    std::string* error_out = nullptr);
std::string serialize_classic_weather_mod_json(const ClassicWeatherModPackConfig& config);

// Deterministic forecast builder for stages 1..34 (+ optional seed, preset override,
// and optional external mod-pack override config). Stages outside 1..34 clamp to [1, 34].
ClassicMatchWeatherForecast build_classic_match_weather_forecast(
    std::uint8_t stage,
    std::uint32_t seed = 0u,
    WeatherPresetOverride preset_override = WeatherPresetOverride::none,
    const ClassicWeatherModPackConfig* mod_config = nullptr) noexcept;

// Builds the trilingual EN / AR (RTL with U+2066..U+2069 isolated numerals) / JA broadcast card.
ClassicWeatherReportCardView build_classic_weather_report_card(
    const ClassicMatchWeatherForecast& forecast,
    ClassicLanguage language,
    const ClassicWeatherPhysicsConfig& physics_config = {},
    const ClassicWeatherModPackConfig* mod_config = nullptr);

// Stateless cycle evaluation & optional PresentationEcsWorld synchronization.
ClassicWeatherCycleSample evaluate_weather_cycle(
    const ClassicMatchWeatherForecast& forecast,
    WeatherCycleMatchPeriod period,
    float period_progress) noexcept;

void apply_weather_cycle_to_ecs(
    PresentationEcsWorld& ecs,
    const ClassicWeatherCycleSample& sample,
    bool allow_rebirth_fx) noexcept;

// Computes physics modifiers for the current weather cycle sample.
// Enforces exact Classic Original purity (4096/4096/4096/0, active=false) when
// config.classic_original == true OR config.enable_weather_physics == false.
ClassicWeatherPhysicsModifiers evaluate_weather_physics_modifiers(
    const ClassicWeatherCycleSample& sample,
    const ClassicWeatherPhysicsConfig& config) noexcept;

// Deterministic 64-bit Q12 fixed-point scaling with half-up rounding.
// Returns `value` unchanged when q12_scale == 4096.
std::int32_t apply_weather_q12_scale(std::int32_t value, std::int32_t q12_scale) noexcept;

// Out-of-line JSON formatting & self-check helpers.
std::string format_weather_report_card_json(const ClassicWeatherReportCardView& card);
std::string format_weather_cycle_sample_json(
    const ClassicWeatherCycleSample& sample,
    const ClassicWeatherPhysicsModifiers& physics);
std::string run_classic_weather_cycle_self_check_json();

} // namespace captain
