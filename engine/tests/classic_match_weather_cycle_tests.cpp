#include "captain/classic_match_weather_cycle.hpp"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <new>
#include <string>
#include <string_view>

namespace {
std::atomic<bool> g_track_allocs{false};
std::atomic<std::size_t> g_alloc_count{0u};
} // namespace

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new(std::size_t size) {
    if (g_track_allocs.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1u, std::memory_order_relaxed);
    }
    void* ptr = std::malloc(size == 0u ? 1u : size);
    if (!ptr) {
        throw std::bad_alloc();
    }
    return ptr;
}

void operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

namespace {

int g_assertions = 0;
int g_failures = 0;

void check_impl(bool cond, const char* expr, int line) {
    ++g_assertions;
    if (!cond) {
        ++g_failures;
        std::cerr << "FAIL [line " << line << "]: " << expr << '\n';
    }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

bool contains_arabic(std::string_view utf8) noexcept {
    for (std::size_t i = 0u; i + 1u < utf8.size(); ++i) {
        const auto b0 = static_cast<unsigned char>(utf8[i]);
        const auto b1 = static_cast<unsigned char>(utf8[i + 1u]);
        if (b0 >= 0xD8u && b0 <= 0xDBu && (b1 & 0xC0u) == 0x80u) {
            return true;
        }
    }
    return false;
}

bool contains_japanese(std::string_view utf8) noexcept {
    for (std::size_t i = 0u; i + 2u < utf8.size(); ++i) {
        const auto b0 = static_cast<unsigned char>(utf8[i]);
        const auto b1 = static_cast<unsigned char>(utf8[i + 1u]);
        const auto b2 = static_cast<unsigned char>(utf8[i + 2u]);
        if (b0 >= 0xE3u && b0 <= 0xE9u && (b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
            return true;
        }
    }
    return false;
}

bool has_balanced_lri_pdi(std::string_view utf8) noexcept {
    int depth = 0;
    for (std::size_t i = 0u; i + 2u < utf8.size(); ++i) {
        const auto b0 = static_cast<unsigned char>(utf8[i]);
        const auto b1 = static_cast<unsigned char>(utf8[i + 1u]);
        const auto b2 = static_cast<unsigned char>(utf8[i + 2u]);
        if (b0 == 0xE2u && b1 == 0x81u) {
            if (b2 == 0xA6u) {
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

bool has_replacement_char(std::string_view utf8) noexcept {
    return utf8.find("\xEF\xBF\xBD") != std::string_view::npos;
}

bool is_balanced_json(std::string_view s) noexcept {
    if (s.size() < 2u || s.front() != '{' || s.back() != '}') {
        return false;
    }
    int depth = 0;
    bool in_str = false;
    bool esc = false;
    for (char ch : s) {
        if (in_str) {
            if (esc) {
                esc = false;
            } else if (ch == '\\') {
                esc = true;
            } else if (ch == '"') {
                in_str = false;
            }
            continue;
        }
        if (ch == '"') {
            in_str = true;
        } else if (ch == '{') {
            ++depth;
        } else if (ch == '}') {
            --depth;
            if (depth < 0) {
                return false;
            }
        }
    }
    return !in_str && depth == 0;
}

void test_all_34_stages_and_trilingual_cards() {
    using namespace captain;

    // Clamping checks for out-of-range stages.
    const auto f_low = build_classic_match_weather_forecast(0u);
    const auto f_high = build_classic_match_weather_forecast(99u);
    CHECK(f_low.stage == 1u);
    CHECK(f_high.stage == 34u);

    // Seed determinism checks.
    const auto f4_seed_a1 = build_classic_match_weather_forecast(4u, 0x12345678u);
    const auto f4_seed_a2 = build_classic_match_weather_forecast(4u, 0x12345678u);
    CHECK(f4_seed_a1.kickoff_time_of_day == f4_seed_a2.kickoff_time_of_day);
    CHECK(f4_seed_a1.kickoff_weather == f4_seed_a2.kickoff_weather);
    CHECK(f4_seed_a1.wind_speed_kmh == f4_seed_a2.wind_speed_kmh);

    // Preset parse round-trips.
    const std::string_view preset_names[] = {
        "none", "sunny_afternoon", "golden_dusk", "night_floodlights",
        "light_rain_dusk", "heavy_rain_storm", "northern_snow",
        "fog_derby", "afternoon_to_night_rain"
    };
    for (std::size_t i = 0u; i < 9u; ++i) {
        WeatherPresetOverride parsed = WeatherPresetOverride::none;
        CHECK(parse_weather_preset_override(preset_names[i], parsed));
        CHECK(to_string(parsed) == preset_names[i]);
    }
    WeatherPresetOverride bad_preset = WeatherPresetOverride::sunny_afternoon;
    CHECK(!parse_weather_preset_override("invalid_weather_preset", bad_preset));
    CHECK(bad_preset == WeatherPresetOverride::sunny_afternoon);

    // Verify all 34 stages across EN / AR(RTL) / JA.
    const ClassicWeatherPhysicsConfig enhanced_cfg{false, true};
    const ClassicWeatherPhysicsConfig classic_cfg{true, false};
    for (std::uint8_t s = 1u; s <= 34u; ++s) {
        const auto f = build_classic_match_weather_forecast(s);
        CHECK(f.stage == s);
        CHECK(f.humidity_pct >= 20u && f.humidity_pct <= 100u);
        CHECK(f.rain_probability_pct <= 100u);

        const auto card_en = build_classic_weather_report_card(f, ClassicLanguage::english, enhanced_cfg);
        const auto card_ar = build_classic_weather_report_card(f, ClassicLanguage::arabic, enhanced_cfg);
        const auto card_ja = build_classic_weather_report_card(f, ClassicLanguage::japanese, classic_cfg);

        CHECK(!card_en.right_to_left);
        CHECK(card_ar.right_to_left);
        CHECK(!card_ja.right_to_left);
        CHECK(card_en.wet_physics_active);
        CHECK(!card_ja.wet_physics_active);

        CHECK(!card_en.header_title.empty() && !card_en.stadium_stage_line.empty());
        CHECK(!card_en.transition_forecast.empty() && !card_en.summary_line.empty());
        CHECK(!has_replacement_char(card_en.summary_line));

        CHECK(contains_arabic(card_ar.header_title));
        CHECK(contains_arabic(card_ar.stadium_stage_line));
        CHECK(contains_arabic(card_ar.transition_forecast));
        CHECK(contains_arabic(card_ar.summary_line));
        CHECK(has_balanced_lri_pdi(card_ar.stadium_stage_line));
        CHECK(has_balanced_lri_pdi(card_ar.wind_label));
        CHECK(has_balanced_lri_pdi(card_ar.temperature_label));
        CHECK(has_balanced_lri_pdi(card_ar.summary_line));
        CHECK(!has_replacement_char(card_ar.summary_line));

        CHECK(contains_japanese(card_ja.header_title));
        CHECK(contains_japanese(card_ja.stadium_stage_line));
        CHECK(contains_japanese(card_ja.transition_forecast));
        CHECK(contains_japanese(card_ja.summary_line));
        CHECK(!has_replacement_char(card_ja.summary_line));
    }

    // Specific Stage 4 mid-match transition text check across 3 languages.
    const auto f4 = build_classic_match_weather_forecast(4u);
    CHECK(f4.has_mid_match_transition);
    CHECK(f4.mid_match_weather == BroadcastWeatherCondition::light_rain);
    const auto c4_en = build_classic_weather_report_card(f4, ClassicLanguage::english, enhanced_cfg);
    const auto c4_ar = build_classic_weather_report_card(f4, ClassicLanguage::arabic, enhanced_cfg);
    const auto c4_ja = build_classic_weather_report_card(f4, ClassicLanguage::japanese, enhanced_cfg);
    CHECK(c4_en.transition_forecast.find("2nd half") != std::string::npos);
    CHECK(c4_ar.transition_forecast.find("الشوط الثاني") != std::string::npos);
    CHECK(c4_ja.transition_forecast.find("後半") != std::string::npos);

    // Stage 11 snow check.
    const auto f11 = build_classic_match_weather_forecast(11u);
    CHECK(f11.kickoff_weather == BroadcastWeatherCondition::snow);
    CHECK(f11.temperature_celsius < 5);
}

void test_day_sunset_night_transitions_and_rollins() {
    using namespace captain;

    // Stage 34 progresses Afternoon -> Golden Dusk -> Night Floodlights.
    const auto f34 = build_classic_match_weather_forecast(34u);
    const ClassicMatchWeatherCycleEvaluator eval34(f34);

    const auto s0 = eval34.evaluate(WeatherCycleMatchPeriod::first_half, 0.05f);
    CHECK(s0.active_time_of_day == MatchTimeOfDay::afternoon);
    CHECK(s0.current_weather == StadiumWeatherKind::clear);
    CHECK(s0.current_light_rig == AmbientLightRigPresetId::daylight);
    CHECK(s0.crossfade_alpha == 0.0f);
    CHECK(s0.floodlight_strength == 0.0f);

    // Mid-transition Afternoon -> Golden Dusk
    const auto s1 = eval34.evaluate(WeatherCycleMatchPeriod::first_half, 0.80f);
    CHECK(s1.current_light_rig == AmbientLightRigPresetId::daylight);
    CHECK(s1.next_light_rig == AmbientLightRigPresetId::sunset_amber);
    CHECK(s1.crossfade_alpha > 0.0f && s1.crossfade_alpha < 1.0f);
    CHECK(s1.floodlight_strength > 0.0f);

    // Halftime: Golden Dusk
    const auto s2 = eval34.evaluate(WeatherCycleMatchPeriod::halftime, 0.50f);
    CHECK(s2.active_time_of_day == MatchTimeOfDay::sunset);
    CHECK(s2.effective_weather == StadiumWeatherKind::dusk_sunset);
    CHECK(s2.current_light_rig == AmbientLightRigPresetId::sunset_amber);
    CHECK(s2.floodlight_strength > s1.floodlight_strength);

    // Mid-2nd half: Golden Dusk -> Night Floodlights
    const auto s3 = eval34.evaluate(WeatherCycleMatchPeriod::second_half, 0.70f);
    CHECK(s3.current_light_rig == AmbientLightRigPresetId::sunset_amber);
    CHECK(s3.next_light_rig == AmbientLightRigPresetId::floodlight_night);
    CHECK(s3.crossfade_alpha > 0.0f && s3.crossfade_alpha < 1.0f);

    // Extra time & shootout: full Night Floodlights
    const auto s4 = eval34.evaluate(WeatherCycleMatchPeriod::extra_time_1, 0.50f);
    const auto s5 = eval34.evaluate(WeatherCycleMatchPeriod::extra_time_2, 0.50f);
    const auto s6 = eval34.evaluate(WeatherCycleMatchPeriod::penalty_shootout, 1.00f);
    CHECK(s4.active_time_of_day == MatchTimeOfDay::night);
    CHECK(s5.active_time_of_day == MatchTimeOfDay::night);
    CHECK(s6.active_time_of_day == MatchTimeOfDay::night);
    CHECK(s6.effective_weather == StadiumWeatherKind::night_championship);
    CHECK(s6.current_light_rig == AmbientLightRigPresetId::floodlight_night);
    CHECK(s6.floodlight_strength >= 0.95f);

    // ClassicMatchPeriod overload parity.
    const auto s_classic = eval34.evaluate(ClassicMatchPeriod::second_half, 0.70f);
    CHECK(s_classic.period == WeatherCycleMatchPeriod::second_half);
    CHECK(std::abs(s_classic.crossfade_alpha - s3.crossfade_alpha) < 1e-6f);

    // Mid-match heavy rain storm roll-in preset.
    const auto f_storm = build_classic_match_weather_forecast(
        1u, 0u, WeatherPresetOverride::afternoon_to_night_rain);
    const ClassicMatchWeatherCycleEvaluator eval_storm(f_storm);
    const auto pre_rain = eval_storm.evaluate(WeatherCycleMatchPeriod::first_half, 0.50f);
    const auto mid_roll = eval_storm.evaluate(WeatherCycleMatchPeriod::second_half, 0.35f);
    const auto full_storm = eval_storm.evaluate(WeatherCycleMatchPeriod::second_half, 0.90f);

    CHECK(pre_rain.precipitation_intensity == 0.0f);
    CHECK(mid_roll.weather_transition_alpha > 0.0f && mid_roll.weather_transition_alpha < 1.0f);
    CHECK(mid_roll.precipitation_intensity > 0.0f && mid_roll.precipitation_intensity < 0.95f);
    CHECK(mid_roll.next_weather == StadiumWeatherKind::stadium_rain);
    CHECK(full_storm.weather_transition_alpha == 1.0f);
    CHECK(full_storm.effective_weather == StadiumWeatherKind::stadium_rain);
    CHECK(full_storm.precipitation_intensity >= 0.90f);
    CHECK(full_storm.active_pitch_condition == PitchSurfaceCondition::slick);
    CHECK(full_storm.ambient_sfx_cue == WeatherAmbientSfxCue::distant_thunder);

    // NaN / Inf / out-of-range progress safety.
    const float nan_val = std::nanf("");
    const float inf_val = INFINITY;
    const auto s_nan = eval34.evaluate(WeatherCycleMatchPeriod::first_half, nan_val);
    const auto s_inf = eval34.evaluate(WeatherCycleMatchPeriod::penalty_shootout, inf_val);
    const auto s_neg = eval34.evaluate(WeatherCycleMatchPeriod::first_half, -5.0f);
    CHECK(s_nan.period_progress == 0.0f && std::isfinite(s_nan.crossfade_alpha));
    CHECK(s_inf.period_progress == 1.0f && std::isfinite(s_inf.floodlight_strength));
    CHECK(s_neg.period_progress == 0.0f);

    // PresentationEcsWorld synchronization honors Original lockout.
    PresentationEcsWorld ecs;
    apply_weather_cycle_to_ecs(ecs, full_storm, false);
    CHECK(ecs.weather_state().kind == StadiumWeatherKind::clear);
    CHECK(ecs.ambient_light_rig().id == AmbientLightRigPresetId::daylight);

    apply_weather_cycle_to_ecs(ecs, full_storm, true);
    CHECK(ecs.weather_state().kind == StadiumWeatherKind::stadium_rain);
    CHECK(ecs.weather_state().intensity >= 0.90f);
}

void test_zero_heap_allocs_in_evaluator() {
    using namespace captain;

    const auto f = build_classic_match_weather_forecast(
        10u, 0u, WeatherPresetOverride::afternoon_to_night_rain);
    ClassicMatchWeatherCycleEvaluator eval(f);
    const ClassicWeatherPhysicsConfig cfg{false, true};

    g_alloc_count.store(0u, std::memory_order_relaxed);
    g_track_allocs.store(true, std::memory_order_release);

    std::int32_t sink = 0;
    const WeatherCycleMatchPeriod periods[6] = {
        WeatherCycleMatchPeriod::first_half,
        WeatherCycleMatchPeriod::halftime,
        WeatherCycleMatchPeriod::second_half,
        WeatherCycleMatchPeriod::extra_time_1,
        WeatherCycleMatchPeriod::extra_time_2,
        WeatherCycleMatchPeriod::penalty_shootout
    };
    for (int iter = 0; iter < 500; ++iter) {
        for (int p = 0; p < 6; ++p) {
            const float prog = static_cast<float>(iter % 101) * 0.01f;
            const auto sample = eval.evaluate(periods[p], prog);
            const auto phys = evaluate_weather_physics_modifiers(sample, cfg);
            sink ^= phys.ball_friction_q12;
        }
    }

    g_track_allocs.store(false, std::memory_order_release);
    CHECK(sink != -999999);
    CHECK(g_alloc_count.load(std::memory_order_relaxed) == 0u);
}

void test_classic_original_purity_and_enhanced_physics_bounds() {
    using namespace captain;

    const ClassicWeatherPhysicsConfig orig_even_if_enabled{true, true};
    const ClassicWeatherPhysicsConfig orig_disabled{true, false};
    const ClassicWeatherPhysicsConfig enhanced_disabled{false, false};
    const ClassicWeatherPhysicsConfig enhanced_enabled{false, true};

    const WeatherCycleMatchPeriod periods[6] = {
        WeatherCycleMatchPeriod::first_half,
        WeatherCycleMatchPeriod::halftime,
        WeatherCycleMatchPeriod::second_half,
        WeatherCycleMatchPeriod::extra_time_1,
        WeatherCycleMatchPeriod::extra_time_2,
        WeatherCycleMatchPeriod::penalty_shootout
    };

    // Exhaustive Classic Original purity check across all 34 stages x 6 periods x 3 steps.
    for (std::uint8_t s = 1u; s <= 34u; ++s) {
        const ClassicMatchWeatherCycleEvaluator eval(build_classic_match_weather_forecast(s));
        for (int p = 0; p < 6; ++p) {
            for (int k = 0; k < 3; ++k) {
                const float t = static_cast<float>(k) * 0.5f;
                const auto sample = eval.evaluate(periods[p], t);

                const auto m1 = evaluate_weather_physics_modifiers(sample, orig_even_if_enabled);
                const auto m2 = evaluate_weather_physics_modifiers(sample, orig_disabled);
                const auto m3 = evaluate_weather_physics_modifiers(sample, enhanced_disabled);

                CHECK(!m1.active && m1.is_identity());
                CHECK(!m2.active && m2.is_identity());
                CHECK(!m3.active && m3.is_identity());
                CHECK(m1.ball_friction_q12 == 4096);
                CHECK(m1.pass_drag_q12 == 4096);
                CHECK(m1.stamina_drain_q12 == 4096);
                CHECK(m1.keeper_slip_penalty == 0);

                // Enhanced/Rebirth bounds check.
                const auto me = evaluate_weather_physics_modifiers(sample, enhanced_enabled);
                CHECK(me.active);
                CHECK(me.ball_friction_q12 >= kMinWeatherBallFrictionQ12 &&
                      me.ball_friction_q12 <= kMaxWeatherBallFrictionQ12);
                CHECK(me.pass_drag_q12 >= kMinWeatherPassDragQ12 &&
                      me.pass_drag_q12 <= kMaxWeatherPassDragQ12);
                CHECK(me.stamina_drain_q12 >= kMinWeatherStaminaDrainQ12 &&
                      me.stamina_drain_q12 <= kMaxWeatherStaminaDrainQ12);
                CHECK(me.keeper_slip_penalty >= kMinWeatherKeeperSlipPenalty &&
                      me.keeper_slip_penalty <= kMaxWeatherKeeperSlipPenalty);
            }
        }
    }

    // Specific Enhanced physics directional invariants:
    // 1. Heavy rain slick pitch: lower friction (skid), higher pass drag, higher stamina drain, keeper slip > 0.
    const ClassicMatchWeatherCycleEvaluator eval_storm(
        build_classic_match_weather_forecast(33u, 0u, WeatherPresetOverride::heavy_rain_storm));
    const auto storm_sample = eval_storm.evaluate(WeatherCycleMatchPeriod::second_half, 0.5f);
    const auto storm_phys = evaluate_weather_physics_modifiers(storm_sample, enhanced_enabled);
    CHECK(storm_phys.active);
    CHECK(storm_phys.ball_friction_q12 < 4096);
    CHECK(storm_phys.pass_drag_q12 > 4096);
    CHECK(storm_phys.stamina_drain_q12 > 4096);
    CHECK(storm_phys.keeper_slip_penalty > 0);

    // 2. Snow: higher pass drag and highest stamina drain.
    const ClassicMatchWeatherCycleEvaluator eval_snow(
        build_classic_match_weather_forecast(11u, 0u, WeatherPresetOverride::northern_snow));
    const auto snow_sample = eval_snow.evaluate(WeatherCycleMatchPeriod::first_half, 0.5f);
    const auto snow_phys = evaluate_weather_physics_modifiers(snow_sample, enhanced_enabled);
    CHECK(snow_phys.active);
    CHECK(snow_phys.pass_drag_q12 > 4096);
    CHECK(snow_phys.stamina_drain_q12 > storm_phys.stamina_drain_q12);
    CHECK(snow_phys.keeper_slip_penalty > 0);

    // 3. Dry clear pitch in Enhanced mode stays neutral (4096/4096/4096/0).
    const ClassicMatchWeatherCycleEvaluator eval_clear(
        build_classic_match_weather_forecast(1u, 0u, WeatherPresetOverride::sunny_afternoon));
    const auto clear_sample = eval_clear.evaluate(WeatherCycleMatchPeriod::first_half, 0.0f);
    const auto clear_phys = evaluate_weather_physics_modifiers(clear_sample, enhanced_enabled);
    CHECK(clear_phys.active);
    CHECK(clear_phys.ball_friction_q12 == 4096);
    CHECK(clear_phys.pass_drag_q12 == 4096);
    CHECK(clear_phys.stamina_drain_q12 == 4096);
    CHECK(clear_phys.keeper_slip_penalty == 0);

    // Q12 fixed-point helper checks.
    CHECK(apply_weather_q12_scale(100, 4096) == 100);
    CHECK(apply_weather_q12_scale(-77, 4096) == -77);
    CHECK(apply_weather_q12_scale(100, 5120) == 125); // 1.25x
    CHECK(apply_weather_q12_scale(100, 3072) == 75);  // 0.75x
}

void test_external_json_mod_pack_overrides() {
    using namespace captain;

    ClassicWeatherModPackConfig cfg{};
    std::string err;
    const std::string valid_json = R"({
        "pack_id": "custom_cup_weather",
        "overrides": [
            {
                "stage": 1,
                "kickoff_time_of_day": "night",
                "target_time_of_day": "night",
                "kickoff_weather": "heavy_rain",
                "mid_match_weather": "heavy_rain",
                "pitch_condition": "slick",
                "wind_condition": "gale",
                "wind_speed_kmh": 44,
                "temperature_celsius": 11,
                "humidity_pct": 94,
                "rain_probability_pct": 95,
                "has_mid_match_transition": false,
                "venue": {
                    "en": "Custom Rain Dome",
                    "ar": "ملعب المطر المخصص",
                    "ja": "カスタム・レインドーム"
                },
                "transition_note": {
                    "en": "Owner storm scenario",
                    "ar": "سيناريو عاصفة مخصص",
                    "ja": "カスタム豪雨シナリオ"
                }
            }
        ]
    })";
    CHECK(parse_classic_weather_mod_json(valid_json, cfg, &err));
    CHECK(err.empty());
    CHECK(cfg.pack_id == "custom_cup_weather");
    CHECK(cfg.overrides.size() == 1u);

    // Round-trip serialize -> parse.
    const std::string rt_json = serialize_classic_weather_mod_json(cfg);
    ClassicWeatherModPackConfig cfg_rt{};
    CHECK(parse_classic_weather_mod_json(rt_json, cfg_rt, &err));
    CHECK(cfg_rt.pack_id == cfg.pack_id);
    CHECK(cfg_rt.overrides.size() == 1u);

    // Apply override to Stage 1 while leaving Stage 2 untouched.
    const auto f1 = build_classic_match_weather_forecast(
        1u, 0u, WeatherPresetOverride::none, &cfg);
    const auto f2 = build_classic_match_weather_forecast(
        2u, 0u, WeatherPresetOverride::none, &cfg);
    CHECK(f1.kickoff_time_of_day == MatchTimeOfDay::night);
    CHECK(f1.kickoff_weather == BroadcastWeatherCondition::heavy_rain);
    CHECK(f1.pitch_condition == PitchSurfaceCondition::slick);
    CHECK(f1.wind_speed_kmh == 44u);
    CHECK(f2.kickoff_time_of_day == MatchTimeOfDay::afternoon);

    const ClassicWeatherPhysicsConfig enh{false, true};
    const auto card1_ar = build_classic_weather_report_card(f1, ClassicLanguage::arabic, enh, &cfg);
    const auto card1_ja = build_classic_weather_report_card(f1, ClassicLanguage::japanese, enh, &cfg);
    CHECK(card1_ar.stadium_stage_line.find("ملعب المطر المخصص") != std::string::npos);
    CHECK(card1_ar.transition_forecast == "سيناريو عاصفة مخصص");
    CHECK(card1_ja.stadium_stage_line.find("カスタム・レインドーム") != std::string::npos);
    CHECK(card1_ja.transition_forecast == "カスタム豪雨シナリオ");

    // Atomic rollback checks on malformed JSON / invalid fields / trailing tokens.
    const char* bad_inputs[] = {
        "",
        "{invalid",
        "{\"pack_id\":\"x\",\"unknown\":1}",
        "{\"overrides\":[{\"stage\":35}]}",
        "{\"overrides\":[{\"stage\":1,\"kickoff_weather\":\"tornado\"}]}",
        "{\"overrides\":[{\"stage\":1,\"transition_period_progress\":1.5}]}",
        "{\"pack_id\":\"x\"} trailing"
    };
    for (const char* bad : bad_inputs) {
        std::string bad_err;
        CHECK(!parse_classic_weather_mod_json(bad, cfg, &bad_err));
        CHECK(!bad_err.empty());
        // cfg must remain byte-for-byte intact on failure.
        CHECK(cfg.pack_id == "custom_cup_weather");
        CHECK(cfg.overrides.size() == 1u);
    }
}

void test_self_check_json() {
    using namespace captain;

    const std::string json = run_classic_weather_cycle_self_check_json();
    CHECK(is_balanced_json(json));
    CHECK(json.find("\"schema\":\"captain.classic.weather_cycle_self_check.v1\"") != std::string::npos);
    CHECK(json.find("\"all_checks_passed\":true") != std::string::npos);
    CHECK(json.find("\"stages_checked\":34") != std::string::npos);
    CHECK(json.find("\"languages_checked\":3") != std::string::npos);
    CHECK(json.find("\"classic_original_identity_verified\":true") != std::string::npos);
    CHECK(json.find("\"wet_physics_bounds_verified\":true") != std::string::npos);
    CHECK(json.find("\"external_mod_json_verified\":true") != std::string::npos);

    // Deterministic repeat check.
    const std::string json2 = run_classic_weather_cycle_self_check_json();
    CHECK(json == json2);
}

} // namespace

int main() {
    test_all_34_stages_and_trilingual_cards();
    test_day_sunset_night_transitions_and_rollins();
    test_zero_heap_allocs_in_evaluator();
    test_classic_original_purity_and_enhanced_physics_bounds();
    test_external_json_mod_pack_overrides();
    test_self_check_json();

    if (g_failures != 0) {
        std::cerr << "classic_match_weather_cycle_tests FAILED: "
                  << g_failures << " / " << g_assertions << " assertions failed.\n";
        return 1;
    }
    std::cout << "classic_match_weather_cycle_tests PASS: "
              << g_assertions << " assertions passed.\n";
    return 0;
}
