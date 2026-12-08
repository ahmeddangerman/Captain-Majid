#include "captain/classic_match_audio_director.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <new>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace {

thread_local bool g_track_allocs = false;
thread_local std::size_t g_tracked_allocs = 0u;

void* tracked_malloc(std::size_t size) {
    if (g_track_allocs) {
        ++g_tracked_allocs;
    }
    const std::size_t alloc_size = (size == 0u) ? 1u : size;
    void* ptr = std::malloc(alloc_size);
    if (ptr == nullptr) {
        throw std::bad_alloc();
    }
    return ptr;
}

} // namespace

#if defined(_MSC_VER)
#define CAPTAIN_AUDIO_TEST_NEW_THROW_SAL _NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#define CAPTAIN_AUDIO_TEST_NEW_NOTHROW_SAL _NODISCARD _Ret_maybenull_ _Success_(return != NULL) _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#define CAPTAIN_AUDIO_TEST_CRTDECL __CRTDECL
#else
#define CAPTAIN_AUDIO_TEST_NEW_THROW_SAL
#define CAPTAIN_AUDIO_TEST_NEW_NOTHROW_SAL
#define CAPTAIN_AUDIO_TEST_CRTDECL
#endif

CAPTAIN_AUDIO_TEST_NEW_THROW_SAL
void* CAPTAIN_AUDIO_TEST_CRTDECL operator new(std::size_t size) {
    return tracked_malloc(size);
}

CAPTAIN_AUDIO_TEST_NEW_THROW_SAL
void* CAPTAIN_AUDIO_TEST_CRTDECL operator new[](std::size_t size) {
    return tracked_malloc(size);
}

CAPTAIN_AUDIO_TEST_NEW_NOTHROW_SAL
void* CAPTAIN_AUDIO_TEST_CRTDECL operator new(std::size_t size, const std::nothrow_t&) noexcept {
    if (g_track_allocs) {
        ++g_tracked_allocs;
    }
    return std::malloc(size == 0u ? 1u : size);
}

CAPTAIN_AUDIO_TEST_NEW_NOTHROW_SAL
void* CAPTAIN_AUDIO_TEST_CRTDECL operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    if (g_track_allocs) {
        ++g_tracked_allocs;
    }
    return std::malloc(size == 0u ? 1u : size);
}

void CAPTAIN_AUDIO_TEST_CRTDECL operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void CAPTAIN_AUDIO_TEST_CRTDECL operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void CAPTAIN_AUDIO_TEST_CRTDECL operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void CAPTAIN_AUDIO_TEST_CRTDECL operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void CAPTAIN_AUDIO_TEST_CRTDECL operator delete(void* ptr, const std::nothrow_t&) noexcept {
    std::free(ptr);
}

void CAPTAIN_AUDIO_TEST_CRTDECL operator delete[](void* ptr, const std::nothrow_t&) noexcept {
    std::free(ptr);
}

namespace {

using namespace captain;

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

struct ZeroAllocGuard {
    ZeroAllocGuard() noexcept {
        g_tracked_allocs = 0u;
        g_track_allocs = true;
    }
    ~ZeroAllocGuard() noexcept {
        g_track_allocs = false;
    }
    std::size_t count() const noexcept {
        return g_tracked_allocs;
    }
};

std::int32_t max_abs_pcm(const std::int16_t* samples, std::size_t count) noexcept {
    std::int32_t peak = 0;
    for (std::size_t i = 0u; i < count; ++i) {
        const std::int32_t s = static_cast<std::int32_t>(samples[i]);
        const std::int32_t a = (s < 0) ? -s : s;
        if (a > peak) {
            peak = a;
        }
    }
    return peak;
}

bool all_zero_pcm(const std::int16_t* samples, std::size_t count) noexcept {
    for (std::size_t i = 0u; i < count; ++i) {
        if (samples[i] != 0) {
            return false;
        }
    }
    return true;
}

bool is_balanced_single_line_json(std::string_view s) noexcept {
    if (s.size() < 2u || s.front() != '{' || s.back() != '}') {
        return false;
    }
    int depth = 0;
    bool in_str = false;
    bool esc = false;
    for (char ch : s) {
        if (ch == '\n' || ch == '\r') {
            return false;
        }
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

struct MockReopenProbe {
    int fail_until_attempt = 0;
    int calls = 0;
};

bool mock_reopen_callback(void* user_data, std::uint32_t /*sample_rate*/) noexcept {
    auto* probe = static_cast<MockReopenProbe*>(user_data);
    if (probe == nullptr) {
        return false;
    }
    ++probe->calls;
    return probe->calls > probe->fail_until_attempt;
}

void test_enums_and_all_cues_render() {
    for (const auto ev : all_match_audio_events()) {
        MatchAudioEventKind parsed{};
        CHECK(parse_match_audio_event_kind(to_string(ev), parsed));
        CHECK(parsed == ev);
    }
    MatchAudioEventKind bad_ev = MatchAudioEventKind::kickoff_whistle;
    CHECK(!parse_match_audio_event_kind("invalid_event", bad_ev));
    CHECK(bad_ev == MatchAudioEventKind::kickoff_whistle);

    const AudioDeviceState states[4] = {
        AudioDeviceState::ready,
        AudioDeviceState::disconnected,
        AudioDeviceState::recovering,
        AudioDeviceState::fallback_silent
    };
    for (const auto st : states) {
        AudioDeviceState parsed{};
        CHECK(parse_audio_device_state(to_string(st), parsed));
        CHECK(parsed == st);
    }

    for (const auto wc : all_weather_ambient_cues()) {
        WeatherAmbientSfxCue parsed{};
        CHECK(parse_weather_ambient_sfx_cue(weather_ambient_sfx_cue_name(wc), parsed));
        CHECK(parsed == wc);
    }

    auto director = std::make_unique<ClassicMatchAudioDirector>(44100u);
    std::vector<std::int16_t> pcm(735u * 2u, 0);
    std::set<std::uint64_t> cue_digests;

    for (const auto ev : all_match_audio_events()) {
        director->reset();
        const auto st = director->trigger_event(ev);
        CHECK(st == AudioTriggerStatus::triggered);
        CHECK(director->active_sfx_count() == 1u);
        std::uint64_t cue_hash = 14695981039346656037ULL;
        std::int32_t max_peak = 0;
        for (int f = 0; f < 6; ++f) {
            director->render_mix_frame(pcm.data(), 735u);
            const std::int32_t peak = max_abs_pcm(pcm.data(), pcm.size());
            if (peak > max_peak) {
                max_peak = peak;
            }
            for (const std::int16_t s : pcm) {
                const std::uint16_t u = static_cast<std::uint16_t>(s);
                cue_hash ^= static_cast<std::uint8_t>(u & 0xFFu);
                cue_hash *= 1099511628211ULL;
                cue_hash ^= static_cast<std::uint8_t>((u >> 8u) & 0xFFu);
                cue_hash *= 1099511628211ULL;
            }
        }
        CHECK(max_peak > 200 && max_peak <= 32767);
        CHECK(cue_digests.insert(cue_hash).second);
    }
    CHECK(cue_digests.size() == kMatchAudioEventCount);

    // Check ClassicWeatherCycleSample sync across all weather cues.
    director->reset();
    ClassicWeatherCycleSample sample{};
    sample.ambient_sfx_cue = WeatherAmbientSfxCue::heavy_rain;
    sample.precipitation_intensity = 0.90f;
    director->sync_weather_ambience(sample);
    for (int f = 0; f < 15; ++f) {
        director->render_mix_frame(pcm.data(), 735u);
    }
    CHECK(director->active_weather_cue() == WeatherAmbientSfxCue::heavy_rain);
    CHECK(director->active_ambience_count() == 1u);
    CHECK(max_abs_pcm(pcm.data(), pcm.size()) > 0);

    // Crossfade to stadium_wind and then none.
    sample.ambient_sfx_cue = WeatherAmbientSfxCue::stadium_wind;
    sample.wind_x = 28.0f;
    sample.wind_y = 6.0f;
    director->sync_weather_ambience(sample);
    CHECK(director->active_ambience_count() == 2u);
    for (int f = 0; f < 40; ++f) {
        director->render_mix_frame(pcm.data(), 735u);
    }
    CHECK(director->active_ambience_count() == 1u);

    director->sync_weather_ambience(WeatherAmbientSfxCue::none);
    for (int f = 0; f < 40; ++f) {
        director->render_mix_frame(pcm.data(), 735u);
    }
    CHECK(director->active_ambience_count() == 0u);
    CHECK(all_zero_pcm(pcm.data(), pcm.size()));
}

void test_polyphony_stealing_and_priority_ducking() {
    auto director = std::make_unique<ClassicMatchAudioDirector>(44100u);
    std::vector<std::int16_t> pcm(735u * 2u, 0);

    AudioTriggerOptions bypass{};
    bypass.bypass_cooldown = true;

    // Fill all 12 slots with low-priority pass_kick (priority 70).
    for (std::size_t i = 0u; i < kAudioDirectorMaxSfxSlots; ++i) {
        CHECK(director->trigger_event(MatchAudioEventKind::pass_kick, bypass) ==
              AudioTriggerStatus::triggered);
    }
    CHECK(director->active_sfx_count() == kAudioDirectorMaxSfxSlots);

    // High-priority goal_roar (255) steals one low-priority slot.
    CHECK(director->trigger_event(MatchAudioEventKind::goal_roar, bypass) ==
          AudioTriggerStatus::stole_lower_priority_slot);
    CHECK(director->snapshot().stolen_slot_count == 1u);

    // Fill all slots with goal_roar (255) and verify low-priority pass_kick (70) is rejected.
    director->reset();
    for (std::size_t i = 0u; i < kAudioDirectorMaxSfxSlots; ++i) {
        CHECK(director->trigger_event(MatchAudioEventKind::goal_roar, bypass) ==
              AudioTriggerStatus::triggered);
    }
    CHECK(director->trigger_event(MatchAudioEventKind::pass_kick, bypass) ==
          AudioTriggerStatus::rejected_priority_full);
    CHECK(director->snapshot().rejected_priority_count == 1u);

    // Verify priority ducking on ambience, BGM telemetry, and lower-priority SFX slot.
    director->reset();
    director->sync_weather_ambience(WeatherAmbientSfxCue::heavy_rain, 4096u);
    for (int f = 0; f < 10; ++f) {
        director->render_mix_frame(pcm.data(), 735u);
    }
    CHECK(director->ambience_duck_gain_q12() == 4096u);
    CHECK(director->bgm_duck_gain_q12() == 4096u);

    CHECK(director->trigger_event(MatchAudioEventKind::crowd_swell) == AudioTriggerStatus::triggered);
    director->render_mix_frame(pcm.data(), 735u);
    director->render_mix_frame(pcm.data(), 735u);
    const std::uint16_t crowd_unducked = director->slot_snapshot(0u).ducked_gain_q12;

    CHECK(director->trigger_event(MatchAudioEventKind::goal_roar) == AudioTriggerStatus::triggered);
    director->render_mix_frame(pcm.data(), 735u);
    const std::uint16_t crowd_ducked = director->slot_snapshot(0u).ducked_gain_q12;

    CHECK(crowd_ducked < crowd_unducked);
    CHECK(director->ambience_duck_gain_q12() < 4096u);
    CHECK(director->bgm_duck_gain_q12() < 4096u);

    // Let goal_roar & crowd_swell finish and verify ducking recovers to 4096.
    for (int f = 0; f < 220; ++f) {
        director->render_mix_frame(pcm.data(), 735u);
    }
    CHECK(director->active_sfx_count() == 0u);
    CHECK(director->ambience_duck_gain_q12() == 4096u);
    CHECK(director->bgm_duck_gain_q12() == 4096u);
}

void test_cooldown_anti_spam_and_q12_envelopes() {
    CHECK(apply_audio_q12_gain(1000, 4096u) == 1000);
    CHECK(apply_audio_q12_gain(1000, 2048u) == 500);
    CHECK(apply_audio_q12_gain(-1000, 2048u) == -500);
    CHECK(apply_audio_q12_gain(1000, 0u) == 0);

    auto director = std::make_unique<ClassicMatchAudioDirector>(44100u);
    std::vector<std::int16_t> pcm(735u * 2u, 0);

    // pass_kick has 60ms default cooldown.
    CHECK(director->trigger_event(MatchAudioEventKind::pass_kick) == AudioTriggerStatus::triggered);
    CHECK(director->trigger_event(MatchAudioEventKind::pass_kick) == AudioTriggerStatus::rejected_cooldown);
    CHECK(director->snapshot().rejected_cooldown_count == 1u);

    // Tick-only cooldown expiration test.
    director->tick(30u);
    CHECK(director->trigger_event(MatchAudioEventKind::pass_kick) == AudioTriggerStatus::rejected_cooldown);
    director->tick(35u);
    CHECK(director->trigger_event(MatchAudioEventKind::pass_kick) == AudioTriggerStatus::triggered);

    // Render-frame cooldown expiration test.
    CHECK(director->trigger_event(MatchAudioEventKind::pass_kick) == AudioTriggerStatus::rejected_cooldown);
    for (int f = 0; f < 5; ++f) {
        director->render_mix_frame(pcm.data(), 735u); // ~83ms
    }
    CHECK(director->trigger_event(MatchAudioEventKind::pass_kick) == AudioTriggerStatus::triggered);

    // Verify attack -> hold -> release -> idle Q12 envelope stages on crowd_swell.
    director->reset();
    CHECK(director->trigger_event(MatchAudioEventKind::crowd_swell) == AudioTriggerStatus::triggered);
    CHECK(director->slot_snapshot(0u).envelope_stage == AudioEnvelopeStage::attack);
    for (int f = 0; f < 2; ++f) {
        director->render_mix_frame(pcm.data(), 735u); // ~33ms into 60ms attack
    }
    const auto attack_snap = director->slot_snapshot(0u);
    CHECK(attack_snap.envelope_stage == AudioEnvelopeStage::attack);
    CHECK(attack_snap.env_gain_q12 > 0u && attack_snap.env_gain_q12 < 4096u);

    for (int f = 0; f < 4; ++f) {
        director->render_mix_frame(pcm.data(), 735u); // into hold
    }
    const auto hold_snap = director->slot_snapshot(0u);
    CHECK(hold_snap.envelope_stage == AudioEnvelopeStage::hold);
    CHECK(hold_snap.env_gain_q12 == 4096u);
}

void test_device_hotplug_state_machine() {
    AudioDeviceRecoveryConfig rcfg{};
    rcfg.reopen_backoff_ms = 30u;
    rcfg.max_reopen_attempts = 3u;
    rcfg.recovery_fade_in_ms = 10u;

    auto director = std::make_unique<ClassicMatchAudioDirector>(44100u, rcfg);
    std::vector<std::int16_t> pcm(441u * 2u, 0); // 10ms frames

    CHECK(director->device_state() == AudioDeviceState::ready);
    director->sync_weather_ambience(WeatherAmbientSfxCue::heavy_rain, 4096u);
    director->trigger_event(MatchAudioEventKind::kickoff_whistle);
    director->render_mix_frame(pcm.data(), 441u);
    CHECK(max_abs_pcm(pcm.data(), pcm.size()) > 0);

    // Automated callback fails twice, succeeds on 3rd attempt.
    MockReopenProbe probe{};
    probe.fail_until_attempt = 2;
    director->set_device_reopen_callback(&mock_reopen_callback, &probe);

    director->notify_device_disconnected(0x88890004u);
    CHECK(director->device_state() == AudioDeviceState::disconnected);
    CHECK(director->snapshot().disconnect_count == 1u);

    // Output must be strictly silent while disconnected.
    director->render_mix_frame(pcm.data(), 441u);
    CHECK(all_zero_pcm(pcm.data(), pcm.size()));

    director->tick(15u);
    CHECK(director->device_state() == AudioDeviceState::disconnected);
    director->tick(15u); // 30ms -> attempt 1 fails -> back to disconnected
    CHECK(probe.calls == 1);
    CHECK(director->device_state() == AudioDeviceState::disconnected);

    director->tick(30u); // attempt 2 fails -> back to disconnected
    CHECK(probe.calls == 2);
    CHECK(director->device_state() == AudioDeviceState::disconnected);

    director->tick(30u); // attempt 3 succeeds -> ready!
    CHECK(probe.calls == 3);
    CHECK(director->device_state() == AudioDeviceState::ready);
    CHECK(director->snapshot().recovery_success_count == 1u);

    // Anti-pop fade-in starts at 0 and ramps back to 4096.
    CHECK(director->snapshot().device_output_gain_q12 == 0u);
    director->render_mix_frame(pcm.data(), 441u);
    CHECK(director->snapshot().device_output_gain_q12 == 4096u);
    CHECK(max_abs_pcm(pcm.data(), pcm.size()) > 0);

    // Exhaust max_reopen_attempts -> fallback_silent -> notify_device_arrived -> ready.
    probe.calls = 0;
    probe.fail_until_attempt = 3;
    director->notify_device_disconnected(0x8889000Au);
    for (int i = 0; i < 3; ++i) {
        director->tick(30u);
    }
    CHECK(director->device_state() == AudioDeviceState::fallback_silent);
    director->render_mix_frame(pcm.data(), 441u);
    CHECK(all_zero_pcm(pcm.data(), pcm.size()));

    // New device plugged in -> probe attempt 4 succeeds!
    director->notify_device_arrived();
    CHECK(director->device_state() == AudioDeviceState::ready);
    CHECK(director->snapshot().recovery_success_count == 2u);
    director->render_mix_frame(pcm.data(), 441u);
    CHECK(max_abs_pcm(pcm.data(), pcm.size()) > 0);
}

void test_json_mod_parser_serializer_and_atomic_errors() {
    const std::string valid_json = R"({
        "schema_version": 1,
        "pack_id": "owner_stadium_sfx_v1",
        "master_gain_q12": 3900,
        "sfx_bus_gain_q12": 4000,
        "ambience_bus_gain_q12": 3200,
        "bgm_duck_floor_q12": 1800,
        "event_overrides": [
            {
                "event": "goal_roar",
                "cue_name": "audio/sfx/custom_goal.wav",
                "priority": 255,
                "gain_q12": 4096,
                "duck_target_q12": 1400,
                "cooldown_ms": 800,
                "attack_ms": 20,
                "hold_ms": 600,
                "release_ms": 400,
                "synth_freq_hz": 587,
                "duration_ms": 1020,
                "default_pan_q8": -32
            },
            {
                "event": "post_hit",
                "cue_name": "audio/sfx/metal_post.wav",
                "default_pan_q8": 128
            }
        ],
        "weather_overrides": [
            {
                "cue": "distant_thunder",
                "cue_name": "audio/amb/custom_thunder.wav",
                "target_gain_q12": 2800,
                "fade_in_ms": 250,
                "fade_out_ms": 600,
                "priority": 45,
                "thunder_interval_ms": 3000
            }
        ]
    })";

    ClassicAudioDirectorModConfig cfg{};
    std::string err = "stale_error";
    CHECK(parse_classic_audio_director_mod_json(valid_json, cfg, &err));
    CHECK(err.empty());
    CHECK(cfg.pack_id == "owner_stadium_sfx_v1");
    CHECK(cfg.master_gain_q12 == 3900u);
    CHECK(cfg.event_overrides.size() == 2u);
    CHECK(cfg.weather_overrides.size() == 1u);

    const std::string serialized = serialize_classic_audio_director_mod_json(cfg);
    CHECK(is_balanced_single_line_json(serialized));
    ClassicAudioDirectorModConfig cfg_rt{};
    CHECK(parse_classic_audio_director_mod_json(serialized, cfg_rt, &err));
    CHECK(cfg_rt.pack_id == cfg.pack_id);
    CHECK(cfg_rt.event_overrides.size() == 2u);
    CHECK(cfg_rt.event_overrides[0].default_pan_q8 == -32);
    CHECK(cfg_rt.event_overrides[1].default_pan_q8 == 128);
    CHECK(cfg_rt.weather_overrides[0].thunder_interval_ms == 3000u);

    auto director = std::make_unique<ClassicMatchAudioDirector>(44100u);
    director->apply_mod_config(cfg_rt);
    CHECK(std::string_view(director->resolved_event_config(MatchAudioEventKind::goal_roar).cue_name.data()) ==
          "audio/sfx/custom_goal.wav");
    CHECK(director->resolved_event_config(MatchAudioEventKind::goal_roar).cooldown_ms == 800u);
    CHECK(director->resolved_weather_config(WeatherAmbientSfxCue::distant_thunder).target_gain_q12 == 2800u);

    director->clear_mod_config();
    CHECK(std::string_view(director->resolved_event_config(MatchAudioEventKind::goal_roar).cue_name.data()) ==
          "default_goal_roar");

    // Atomic error rejection checks: cfg must remain byte-for-byte untouched.
    const char* bad_inputs[] = {
        "",
        "{broken",
        "{\"schema_version\":2}",
        "{\"pack_id\":\"x\",\"unknown_field\":1}",
        "{\"pack_id\":\"x\",\"pack_id\":\"y\"}",
        "{\"event_overrides\":[{}]}",
        "{\"event_overrides\":[{\"event\":\"unknown_sfx\"}]}",
        "{\"event_overrides\":[{\"event\":\"pass_kick\",\"cue_name\":\"../secret.wav\"}]}",
        "{\"event_overrides\":[{\"event\":\"pass_kick\",\"gain_q12\":5000}]}",
        "{\"event_overrides\":[{\"event\":\"pass_kick\"},{\"event\":\"pass_kick\"}]}",
        "{\"weather_overrides\":[{\"cue\":\"tornado\"}]}",
        "{\"weather_overrides\":[{\"cue\":\"light_rain\"},{\"cue\":\"light_rain\"}]}",
        "{\"pack_id\":\"x\"} trailing_garbage"
    };
    for (const char* bad : bad_inputs) {
        std::string bad_err;
        CHECK(!parse_classic_audio_director_mod_json(bad, cfg, &bad_err));
        CHECK(!bad_err.empty());
        CHECK(cfg.pack_id == "owner_stadium_sfx_v1");
        CHECK(cfg.event_overrides.size() == 2u);
        CHECK(cfg.weather_overrides.size() == 1u);
    }
}

void test_zero_alloc_hot_loop() {
    static_assert(sizeof(ClassicMatchAudioDirector) <= 4096u,
                  "ClassicMatchAudioDirector stack footprint must stay compact");

    AudioDeviceRecoveryConfig rcfg{};
    rcfg.reopen_backoff_ms = 32u;
    rcfg.max_reopen_attempts = 2u;
    rcfg.recovery_fade_in_ms = 8u;

    auto director = std::make_unique<ClassicMatchAudioDirector>(44100u, rcfg);
    MockReopenProbe probe{};
    probe.fail_until_attempt = 1;
    director->set_device_reopen_callback(&mock_reopen_callback, &probe);

    std::vector<std::int16_t> pcm(735u * 2u, 0);
    const auto& events = all_match_audio_events();
    const auto& weathers = all_weather_ambient_cues();

    std::uint64_t pcm_checksum = 0u;
    std::size_t allocs = 0u;
    {
        ZeroAllocGuard guard;
        for (int frame = 0; frame < 600; ++frame) {
            if (frame == 120) {
                director->notify_device_disconnected(42u);
            }
            director->tick(16u);

            if ((frame % 15) == 0) {
                const auto ev = events[static_cast<std::size_t>(frame / 15) % events.size()];
                (void)director->trigger_event(ev);
            }
            if ((frame % 90) == 0) {
                const auto wc = weathers[static_cast<std::size_t>(frame / 90) % weathers.size()];
                director->sync_weather_ambience(wc, 3600u);
            }

            director->render_mix_frame(pcm.data(), 735u);
            for (std::size_t k = 0u; k < pcm.size(); ++k) {
                pcm_checksum += static_cast<std::uint64_t>(static_cast<std::uint16_t>(pcm[k]));
            }
        }
        allocs = guard.count();
    }

    CHECK(allocs == 0u);
    CHECK(pcm_checksum > 0u);
    CHECK(director->snapshot().frames_rendered == 600ULL * 735ULL);
    CHECK(director->snapshot().ticks_elapsed == 600ULL);
    CHECK(director->device_state() == AudioDeviceState::ready);
    std::cout << "zero_alloc_hot_loop_600_frames: allocs=" << allocs
              << " checksum=" << pcm_checksum << '\n';
}

void test_4ch_bgm_campaign_states_and_stage34_ending() {
    for (const auto st : all_match_audio_bgm_states()) {
        MatchAudioBgmState parsed{};
        CHECK(parse_match_audio_bgm_state(to_string(st), parsed));
        CHECK(parsed == st);
    }
    MatchAudioBgmState bad_bgm = MatchAudioBgmState::none;
    CHECK(!parse_match_audio_bgm_state("invalid_bgm", bad_bgm));
    CHECK(bad_bgm == MatchAudioBgmState::none);

    // Verify 34-stage campaign resolution including Stage 34 World Final & ending theme.
    {
        MatchAudioCampaignContext ctx{};
        ctx.stage_number = 1u;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::sao_paulo_match);
        ctx.stage_number = 6u;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::sao_paulo_match);
        ctx.stage_number = 7u;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::japan_youth_match);
        ctx.stage_number = 15u;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::japan_youth_match);
        ctx.stage_number = 16u;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::world_youth_match);
        ctx.stage_number = 33u;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::world_youth_match);
        ctx.stage_number = 34u;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::brazil_final_match);

        ctx.is_duel = true;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::rival_duel);
        ctx.is_special_shot = true;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::special_shot_climax);
        ctx.is_duel = false;
        ctx.is_special_shot = false;
        ctx.is_halftime = true;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::halftime);
        ctx.is_halftime = false;
        ctx.is_penalty_shootout = true;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::penalty_shootout);
        ctx.is_penalty_shootout = false;
        ctx.stage_number = 20u;
        ctx.is_match_finished = true;
        ctx.home_won = true;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::victory);
        ctx.home_won = false;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::defeat);

        // Stage 34 World Final victory triggers Stage 34 World Final ending theme.
        ctx.stage_number = 34u;
        ctx.home_won = true;
        ctx.campaign_ending = true;
        CHECK(resolve_match_audio_bgm_state(ctx) == MatchAudioBgmState::stage34_world_final_ending);
    }

    // Render every active BGM state zero-alloc and verify unique digests + healthy peak.
    auto director = std::make_unique<ClassicMatchAudioDirector>(44100u);
    std::vector<std::int16_t> pcm(4410u * 2u, 0);
    std::set<std::uint64_t> bgm_digests;
    std::array<std::uint64_t, kMatchAudioBgmStateCount> hashes{};
    std::size_t hash_count = 0u;
    std::size_t allocs = 0u;

    {
        ZeroAllocGuard guard;
        for (const auto st : all_match_audio_bgm_states()) {
            if (st == MatchAudioBgmState::none) {
                continue;
            }
            director->reset();
            director->set_bgm_state(st, 0u);
            CHECK(director->is_bgm_playing());
            CHECK(director->active_bgm_state() == st);
            director->render_mix_frame(pcm.data(), 4410u);
            const std::int32_t peak = max_abs_pcm(pcm.data(), pcm.size());
            CHECK(peak > 1000 && peak <= 32767);
            std::uint64_t h = 14695981039346656037ULL;
            for (const std::int16_t s : pcm) {
                const std::uint16_t u = static_cast<std::uint16_t>(s);
                h ^= static_cast<std::uint8_t>(u & 0xFFu);
                h *= 1099511628211ULL;
                h ^= static_cast<std::uint8_t>((u >> 8u) & 0xFFu);
                h *= 1099511628211ULL;
            }
            if (hash_count < hashes.size()) {
                hashes[hash_count++] = h;
            }
        }

        // Crossfade from Stage 34 World Final match to Stage 34 World Final ending theme.
        director->reset();
        MatchAudioCampaignContext cctx{};
        cctx.stage_number = 34u;
        CHECK(director->sync_campaign_state(cctx, 0u) == MatchAudioBgmState::brazil_final_match);
        director->render_mix_frame(pcm.data(), 2205u);
        cctx.is_match_finished = true;
        cctx.home_won = true;
        cctx.campaign_ending = true;
        CHECK(director->sync_campaign_state(cctx, 120u) == MatchAudioBgmState::stage34_world_final_ending);
        CHECK(director->is_bgm_crossfading());
        director->render_mix_frame(pcm.data(), 4410u);
        director->render_mix_frame(pcm.data(), 4410u);
        CHECK(!director->is_bgm_crossfading());
        CHECK(director->snapshot().active_bgm_state == MatchAudioBgmState::stage34_world_final_ending);

        // Verify BGM ducks under high-priority gameplay cue and recovers cleanly.
        CHECK(director->trigger_event(MatchAudioEventKind::special_shot_charge) == AudioTriggerStatus::triggered);
        director->render_mix_frame(pcm.data(), 735u);
        CHECK(director->bgm_duck_gain_q12() < 4096u);
        for (int f = 0; f < 160; ++f) {
            director->render_mix_frame(pcm.data(), 735u);
        }
        CHECK(director->bgm_duck_gain_q12() == 4096u);

        // Fade-out stop_bgm returns to silence cleanly.
        director->stop_bgm(50u);
        CHECK(director->is_bgm_crossfading());
        director->render_mix_frame(pcm.data(), 4410u);
        CHECK(!director->is_bgm_playing());
        director->render_mix_frame(pcm.data(), 735u);
        CHECK(all_zero_pcm(pcm.data(), 735u * 2u));

        allocs = guard.count();
    }
    CHECK(allocs == 0u);
    for (std::size_t i = 0u; i < hash_count; ++i) {
        CHECK(bgm_digests.insert(hashes[i]).second);
    }
    CHECK(bgm_digests.size() == kMatchAudioBgmStateCount - 1u);
}

void test_smooth_volume_and_mute_transitions() {
    auto director = std::make_unique<ClassicMatchAudioDirector>(44100u);
    std::vector<std::int16_t> pcm(441u * 2u, 0); // 10 ms at 44100 Hz
    std::size_t allocs = 0u;

    {
        ZeroAllocGuard guard;
        director->set_bgm_state(MatchAudioBgmState::sao_paulo_match, 0u);
        director->render_mix_frame(pcm.data(), 441u);
        CHECK(max_abs_pcm(pcm.data(), pcm.size()) > 1000);

        // Smooth master gain ramp down over 20 ms (882 samples).
        director->set_master_gain_smooth_q12(1024u, 20u);
        CHECK(director->snapshot().master_gain_q12 == 1024u);
        director->render_mix_frame(pcm.data(), 441u); // halfway (10 ms)
        const std::uint16_t mid_gain = director->snapshot().effective_master_gain_q12;
        CHECK(mid_gain > 1024u && mid_gain < 4096u);
        director->render_mix_frame(pcm.data(), 441u); // complete
        CHECK(director->snapshot().effective_master_gain_q12 == 1024u);

        // Smooth bus gain ramps (BGM, SFX, Ambience).
        director->set_bgm_bus_gain_smooth_q12(2048u, 15u);
        director->set_sfx_bus_gain_smooth_q12(3072u, 15u);
        director->set_ambience_bus_gain_smooth_q12(1536u, 15u);
        director->render_mix_frame(pcm.data(), 441u);
        CHECK(director->snapshot().bgm_bus_gain_q12 == 2048u);

        // Smooth mute fade-out over 20 ms -> silent once complete.
        director->set_muted_with_fade(true, 20u);
        CHECK(!director->is_muted());
        CHECK(director->is_mute_fading());
        director->render_mix_frame(pcm.data(), 441u); // mid-fade: still fading & audible
        CHECK(director->is_mute_fading());
        CHECK(director->mute_fade_gain_q12() > 0u && director->mute_fade_gain_q12() < 4096u);
        director->render_mix_frame(pcm.data(), 441u); // completes at 20 ms
        CHECK(!director->is_mute_fading());
        CHECK(director->is_muted());
        CHECK(director->mute_fade_gain_q12() == 0u);
        director->render_mix_frame(pcm.data(), 441u);
        CHECK(all_zero_pcm(pcm.data(), pcm.size()));

        // Smooth unmute fade-in over 20 ms.
        director->set_muted_with_fade(false, 20u);
        CHECK(!director->is_muted());
        CHECK(director->is_mute_fading());
        director->render_mix_frame(pcm.data(), 441u);
        CHECK(director->mute_fade_gain_q12() > 0u && director->mute_fade_gain_q12() < 4096u);
        director->render_mix_frame(pcm.data(), 441u);
        CHECK(!director->is_mute_fading());
        CHECK(director->mute_fade_gain_q12() == 4096u);
        CHECK(max_abs_pcm(pcm.data(), pcm.size()) > 100);

        // Immediate set_muted(true) still silences instantaneously.
        director->set_muted(true);
        CHECK(director->is_muted());
        director->render_mix_frame(pcm.data(), 441u);
        CHECK(all_zero_pcm(pcm.data(), pcm.size()));

        allocs = guard.count();
    }
    CHECK(allocs == 0u);
}

void test_self_check_json() {
    const std::string j1 = run_classic_audio_director_self_check_json();
    const std::string j2 = run_classic_audio_director_self_check_json();
    CHECK(is_balanced_single_line_json(j1));
    CHECK(j1 == j2);
    CHECK(j1.find("\"schema\":\"captain.classic.audio_director_self_check.v1\"") != std::string::npos);
    CHECK(j1.find("\"all_checks_passed\":true") != std::string::npos);
    CHECK(j1.find("\"campaign_bgm_ok\":true") != std::string::npos);
    CHECK(j1.find("\"digest\":\"0x") != std::string::npos);
    std::cout << "self_check_json: " << j1 << '\n';
}

} // namespace

int main() {
    test_enums_and_all_cues_render();
    test_polyphony_stealing_and_priority_ducking();
    test_cooldown_anti_spam_and_q12_envelopes();
    test_device_hotplug_state_machine();
    test_json_mod_parser_serializer_and_atomic_errors();
    test_zero_alloc_hot_loop();
    test_4ch_bgm_campaign_states_and_stage34_ending();
    test_smooth_volume_and_mute_transitions();
    test_self_check_json();

    if (g_failures != 0) {
        std::cerr << "classic_match_audio_director_tests FAILED: "
                  << g_failures << " / " << g_assertions << " assertions failed.\n";
        return 1;
    }
    std::cout << "classic_match_audio_director_tests PASS: "
              << g_assertions << " assertions passed.\n";
    return 0;
}
