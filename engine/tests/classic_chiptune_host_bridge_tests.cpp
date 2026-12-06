#include "captain/classic_chiptune_host_bridge.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <new>
#include <stdexcept>
#include <string>
#include <type_traits>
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
#define CAPTAIN_BRIDGE_TEST_NEW_THROW_SAL _NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#define CAPTAIN_BRIDGE_TEST_NEW_NOTHROW_SAL _NODISCARD _Ret_maybenull_ _Success_(return != NULL) _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#define CAPTAIN_BRIDGE_TEST_CRTDECL __CRTDECL
#else
#define CAPTAIN_BRIDGE_TEST_NEW_THROW_SAL
#define CAPTAIN_BRIDGE_TEST_NEW_NOTHROW_SAL
#define CAPTAIN_BRIDGE_TEST_CRTDECL
#endif

CAPTAIN_BRIDGE_TEST_NEW_THROW_SAL
void* CAPTAIN_BRIDGE_TEST_CRTDECL operator new(std::size_t size) {
    return tracked_malloc(size);
}

CAPTAIN_BRIDGE_TEST_NEW_THROW_SAL
void* CAPTAIN_BRIDGE_TEST_CRTDECL operator new[](std::size_t size) {
    return tracked_malloc(size);
}

CAPTAIN_BRIDGE_TEST_NEW_NOTHROW_SAL
void* CAPTAIN_BRIDGE_TEST_CRTDECL operator new(std::size_t size, const std::nothrow_t&) noexcept {
    if (g_track_allocs) {
        ++g_tracked_allocs;
    }
    return std::malloc(size == 0u ? 1u : size);
}

CAPTAIN_BRIDGE_TEST_NEW_NOTHROW_SAL
void* CAPTAIN_BRIDGE_TEST_CRTDECL operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    if (g_track_allocs) {
        ++g_tracked_allocs;
    }
    return std::malloc(size == 0u ? 1u : size);
}

void CAPTAIN_BRIDGE_TEST_CRTDECL operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void CAPTAIN_BRIDGE_TEST_CRTDECL operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void CAPTAIN_BRIDGE_TEST_CRTDECL operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void CAPTAIN_BRIDGE_TEST_CRTDECL operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void CAPTAIN_BRIDGE_TEST_CRTDECL operator delete(void* ptr, const std::nothrow_t&) noexcept {
    std::free(ptr);
}

void CAPTAIN_BRIDGE_TEST_CRTDECL operator delete[](void* ptr, const std::nothrow_t&) noexcept {
    std::free(ptr);
}

namespace {

using namespace captain;

int g_assertions = 0;

[[noreturn]] void fail_check(const char* expr, int line) {
    throw std::runtime_error(std::string("Bridge check failed at line ") + std::to_string(line) + ": " + expr);
}

#define CHECK(cond)                                \
    do {                                           \
        ++g_assertions;                            \
        if (!(cond)) {                             \
            fail_check(#cond, __LINE__);           \
        }                                          \
    } while (false)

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

double pcm_rms(const std::int16_t* samples, std::size_t count) {
    if (samples == nullptr || count == 0u) {
        return 0.0;
    }
    double sum_sq = 0.0;
    for (std::size_t i = 0u; i < count; ++i) {
        const double v = static_cast<double>(samples[i]) / 32768.0;
        sum_sq += v * v;
    }
    return std::sqrt(sum_sq / static_cast<double>(count));
}

void test_full_match_lifecycle_and_zero_alloc() {
    static_assert(sizeof(ClassicChiptuneHostBridge) <= 2560u,
                  "ClassicChiptuneHostBridge must remain compact for Win32/analyze stack safety");
    static_assert(std::is_trivially_copyable_v<ClassicHostAudioFrameInput>,
                  "ClassicHostAudioFrameInput must be trivially copyable");
    static_assert(std::is_trivially_copyable_v<ClassicHostAudioBridgeStatus>,
                  "ClassicHostAudioBridgeStatus must be trivially copyable");

    constexpr std::size_t kFrameStep = 735u; // 1 video frame (60 Hz) at 44100 Hz
    std::vector<std::int16_t> pcm(kFrameStep * 6u, 0);
    std::uint64_t lifecycle_digest = 0xCBF29CE484222325ULL;
    std::size_t allocs = 0u;

    auto mix_hash = [&](std::size_t n) {
        for (std::size_t i = 0u; i < n; ++i) {
            const std::uint16_t u = static_cast<std::uint16_t>(pcm[i]);
            lifecycle_digest ^= static_cast<std::uint8_t>(u & 0xFFu);
            lifecycle_digest *= 0x100000001B3ULL;
            lifecycle_digest ^= static_cast<std::uint8_t>((u >> 8u) & 0xFFu);
            lifecycle_digest *= 0x100000001B3ULL;
        }
    };

    {
        ZeroAllocGuard guard;
        ClassicChiptuneHostBridge bridge(kClassicChiptuneSampleRate);
        bridge.set_crowd_gain_percent(40u);
        bridge.set_pause_fade_ms(20u);
        bridge.set_urgency_ramp_frames(1470u);

        ClassicHostAudioFrameInput in{};
        in.stage_number = 1u;
        in.period = 1u;
        in.clock_seconds_remaining = 180u;
        in.flow_state = ClassicHostMatchFlowState::title;
        in.event_mask = classic_host_audio_event_bit(ClassicHostAudioEventKind::menu_confirm);
        auto st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::title_theme);
        CHECK(st.active_sfx_count == 1u);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 2u);
        CHECK(max_abs_pcm(pcm.data(), kFrameStep * 2u) <= 32767);
        mix_hash(kFrameStep * 2u);

        // Password -> Stage 1 Kickoff -> Field Play
        in.flow_state = ClassicHostMatchFlowState::password_menu;
        in.event_mask = classic_host_audio_event_bit(ClassicHostAudioEventKind::password_valid);
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::password_menu);
        CHECK(st.stinger_active);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 2u);
        mix_hash(kFrameStep * 2u);

        in.flow_state = ClassicHostMatchFlowState::kickoff;
        in.event_mask = classic_host_audio_event_bit(ClassicHostAudioEventKind::whistle_kickoff);
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::sao_paulo_match);
        CHECK(st.active_crowd == ClassicCrowdEnvelopeKind::kickoff_buzz);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 4u);
        mix_hash(kFrameStep * 4u);

        // Rival duel & special shot -> goal scored
        in.flow_state = ClassicHostMatchFlowState::rival_duel;
        in.event_mask = classic_host_audio_event_bit(ClassicHostAudioEventKind::rival_intro);
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::rival_duel_tension);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 3u);
        mix_hash(kFrameStep * 3u);

        in.flow_state = ClassicHostMatchFlowState::special_shot_cinematic;
        in.event_mask = classic_host_audio_event_bit(ClassicHostAudioEventKind::special_shot_charge) |
                        classic_host_audio_event_bit(ClassicHostAudioEventKind::special_shot_launch);
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::special_shot_climax);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 4u);
        mix_hash(kFrameStep * 4u);

        bridge.dispatch_event(ClassicHostAudioEventKind::goal_scored);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 4u);
        CHECK(max_abs_pcm(pcm.data(), kFrameStep * 4u) <= 32767);
        mix_hash(kFrameStep * 4u);

        // Halftime -> 2nd Half late-clock urgency ramp -> Pause & Resume -> ET -> PK -> Victory
        in.flow_state = ClassicHostMatchFlowState::halftime_tactics;
        in.event_mask = classic_host_audio_event_bit(ClassicHostAudioEventKind::whistle_halftime);
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::halftime_tactics);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 3u);
        mix_hash(kFrameStep * 3u);

        in.stage_number = 12u; // Japan Youth
        in.period = 2u;
        in.clock_seconds_remaining = 12u;
        in.flow_state = ClassicHostMatchFlowState::field_play;
        in.event_mask = 0u;
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::japan_youth_match);
        CHECK(st.urgency_active);
        CHECK(st.urgency_ramping);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 3u);
        CHECK(!bridge.status().urgency_ramping);
        CHECK(bridge.status().tempo_scale_q12 > kClassicChiptuneUnityQ12);
        mix_hash(kFrameStep * 3u);

        // Pause with fade -> freeze -> unpause
        in.paused = true;
        st = bridge.sync_simulation_state(in);
        CHECK(st.paused);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 2u);
        mix_hash(kFrameStep * 2u);

        in.paused = false;
        st = bridge.sync_simulation_state(in);
        CHECK(!st.paused);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 2u);
        mix_hash(kFrameStep * 2u);

        // Stage 34 Brazil Final -> Extra Time -> Penalty Shootout -> Victory
        in.stage_number = 34u;
        in.period = 3u;
        in.clock_seconds_remaining = 90u;
        in.flow_state = ClassicHostMatchFlowState::extra_time;
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::brazil_final_match);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 2u);
        mix_hash(kFrameStep * 2u);

        in.period = 5u;
        in.flow_state = ClassicHostMatchFlowState::field_play; // period 5 maps cleanly to PK!
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::penalty_shootout);
        CHECK(st.active_crowd == ClassicCrowdEnvelopeKind::penalty_tension);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 2u);
        mix_hash(kFrameStep * 2u);

        in.flow_state = ClassicHostMatchFlowState::victory_result;
        in.event_mask = classic_host_audio_event_bit(ClassicHostAudioEventKind::stage_clear);
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::victory_fanfare);
        bridge.render_pcm_frames(pcm.data(), kFrameStep * 4u);
        mix_hash(kFrameStep * 4u);

        allocs = guard.count();
    }
    CHECK(allocs == 0u);
    std::cout << "[bridge_lifecycle_digest]=0x"
              << std::hex << std::uppercase << std::setw(16) << std::setfill('0') << lifecycle_digest
              << std::dec << "\n";
}

void test_custom_pack_mutual_exclusion_with_sfx_crowd_stingers() {
    constexpr std::size_t kBufFrames = 8820u; // 200 ms at 44100 Hz
    std::vector<std::int16_t> buf(kBufFrames, 0);
    std::size_t allocs = 0u;

    {
        ZeroAllocGuard guard;
        ClassicChiptuneHostBridge bridge(kClassicChiptuneSampleRate);
        bridge.set_auto_crowd_enabled(false); // manual crowd control for clean isolation test
        bridge.set_crowd_gain_percent(60u);

        // Override ONLY title_theme and sao_paulo_match with external WAV pack.
        const std::uint32_t override_mask =
            classic_chiptune_theme_mask_bit(ClassicChiptuneTheme::title_theme) |
            classic_chiptune_theme_mask_bit(ClassicChiptuneTheme::sao_paulo_match);
        bridge.set_custom_pack_track_mask(override_mask, true, ClassicBgmSourceFormat::custom_wav);

        // 1. Overridden Stage 1 (sao_paulo_match) with no SFX/crowd/stinger -> synthesized BGM muted (pure 0).
        ClassicHostAudioFrameInput in{};
        in.stage_number = 1u;
        in.period = 1u;
        in.flow_state = ClassicHostMatchFlowState::field_play;
        auto st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::sao_paulo_match);
        CHECK(st.bgm_overridden_by_custom_pack);
        CHECK(st.bgm_source == BgmPlaybackSource::custom_pack_wav);

        bridge.render_pcm_frames(buf.data(), buf.size());
        CHECK(max_abs_pcm(buf.data(), buf.size()) == 0);

        // 2. While BGM stays overridden/muted, SFX, stingers, and crowd swells STILL render cleanly!
        bridge.dispatch_event(ClassicHostAudioEventKind::tackle_clash);
        bridge.render_pcm_frames(buf.data(), buf.size());
        CHECK(max_abs_pcm(buf.data(), buf.size()) > 1500);
        CHECK(max_abs_pcm(buf.data(), buf.size()) <= 32767);
        CHECK(pcm_rms(buf.data(), buf.size()) >= 0.03);

        // Stinger while BGM overridden
        bridge.dispatch_event(ClassicHostAudioEventKind::goal_scored);
        CHECK(bridge.status().stinger_active);
        bridge.render_pcm_frames(buf.data(), buf.size());
        CHECK(max_abs_pcm(buf.data(), buf.size()) > 2000);
        CHECK(max_abs_pcm(buf.data(), buf.size()) <= 32767);
        CHECK(pcm_rms(buf.data(), buf.size()) >= 0.05);

        // Clear stinger & SFX, enable crowd swell alone -> still renders crowd while BGM muted
        bridge.sequencer().stop_stinger();
        bridge.sequencer().stop_all_sfx();
        bridge.sequencer().set_crowd_envelope(ClassicCrowdEnvelopeKind::goal_swell, 1000u);
        bridge.render_pcm_frames(buf.data(), buf.size());
        CHECK(max_abs_pcm(buf.data(), buf.size()) > 200);
        CHECK(pcm_rms(buf.data(), buf.size()) >= 0.005);

        // 3. Switch to un-overridden Stage 7 (japan_youth_match) with no SFX/crowd -> built-in BGM plays!
        bridge.sequencer().set_crowd_envelope(ClassicCrowdEnvelopeKind::off, 0u);
        in.stage_number = 7u;
        st = bridge.sync_simulation_state(in);
        CHECK(st.active_bgm_theme == ClassicChiptuneTheme::japan_youth_match);
        CHECK(!st.bgm_overridden_by_custom_pack);
        CHECK(st.bgm_source == BgmPlaybackSource::builtin_chiptune_sequencer);

        // Render past crossfade and verify built-in BGM is non-silent.
        bridge.render_pcm_frames(buf.data(), buf.size());
        bridge.render_pcm_frames(buf.data(), buf.size());
        CHECK(max_abs_pcm(buf.data(), buf.size()) > 2000);
        CHECK(pcm_rms(buf.data(), buf.size()) >= 0.05);

        // 4. Clearing custom pack restores Stage 1 built-in BGM cleanly.
        bridge.clear_custom_pack();
        in.stage_number = 1u;
        st = bridge.sync_simulation_state(in);
        CHECK(!st.bgm_overridden_by_custom_pack);
        bridge.render_pcm_frames(buf.data(), buf.size());
        CHECK(max_abs_pcm(buf.data(), buf.size()) > 2000);

        allocs = guard.count();
    }
    CHECK(allocs == 0u);
}

void test_all_events_and_34_stage_sweep_zero_alloc() {
    std::vector<std::int16_t> buf(1024u, 0);
    std::size_t allocs = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneHostBridge bridge(kClassicChiptuneSampleRate);

        for (std::uint8_t s = 1u; s <= 34u; ++s) {
            ClassicHostAudioFrameInput in{};
            in.stage_number = s;
            in.period = static_cast<std::uint8_t>((s % 4u) + 1u);
            in.clock_seconds_remaining = static_cast<std::uint16_t>(10u + (s * 5u));
            in.flow_state = ClassicHostMatchFlowState::field_play;
            const auto st = bridge.sync_simulation_state(in);
            CHECK(st.sync_tick_count == static_cast<std::uint64_t>(s));
            bridge.render_pcm_frames(buf.data(), buf.size());
            CHECK(max_abs_pcm(buf.data(), buf.size()) <= 32767);
        }

        for (std::size_t ev = 0u; ev < kClassicHostAudioEventCount; ++ev) {
            bridge.dispatch_event(static_cast<ClassicHostAudioEventKind>(ev));
            bridge.render_pcm_frames(buf.data(), buf.size());
            CHECK(max_abs_pcm(buf.data(), buf.size()) <= 32767);
        }

        bridge.reset();
        CHECK(bridge.status().sync_tick_count == 0u);
        allocs = guard.count();
    }
    CHECK(allocs == 0u);
}

} // namespace

int main() {
    try {
        test_full_match_lifecycle_and_zero_alloc();
        test_custom_pack_mutual_exclusion_with_sfx_crowd_stingers();
        test_all_events_and_34_stage_sweep_zero_alloc();
        std::cout << "classic_chiptune_host_bridge_tests: PASS ("
                  << g_assertions << " assertions, allocs=0 in bridge/render paths)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "classic_chiptune_host_bridge_tests: FAIL: " << ex.what() << "\n";
        return 1;
    }
}
