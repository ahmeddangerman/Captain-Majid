#include "captain/classic_chiptune_sequencer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <limits>
#include <new>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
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
#define CAPTAIN_TEST_NEW_THROW_SAL _NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#define CAPTAIN_TEST_NEW_NOTHROW_SAL _NODISCARD _Ret_maybenull_ _Success_(return != NULL) _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#define CAPTAIN_TEST_CRTDECL __CRTDECL
#else
#define CAPTAIN_TEST_NEW_THROW_SAL
#define CAPTAIN_TEST_NEW_NOTHROW_SAL
#define CAPTAIN_TEST_CRTDECL
#endif

CAPTAIN_TEST_NEW_THROW_SAL
void* CAPTAIN_TEST_CRTDECL operator new(std::size_t size) {
    return tracked_malloc(size);
}

CAPTAIN_TEST_NEW_THROW_SAL
void* CAPTAIN_TEST_CRTDECL operator new[](std::size_t size) {
    return tracked_malloc(size);
}

CAPTAIN_TEST_NEW_NOTHROW_SAL
void* CAPTAIN_TEST_CRTDECL operator new(std::size_t size, const std::nothrow_t&) noexcept {
    if (g_track_allocs) {
        ++g_tracked_allocs;
    }
    return std::malloc(size == 0u ? 1u : size);
}

CAPTAIN_TEST_NEW_NOTHROW_SAL
void* CAPTAIN_TEST_CRTDECL operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    if (g_track_allocs) {
        ++g_tracked_allocs;
    }
    return std::malloc(size == 0u ? 1u : size);
}

void CAPTAIN_TEST_CRTDECL operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void CAPTAIN_TEST_CRTDECL operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void CAPTAIN_TEST_CRTDECL operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void CAPTAIN_TEST_CRTDECL operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void CAPTAIN_TEST_CRTDECL operator delete(void* ptr, const std::nothrow_t&) noexcept {
    std::free(ptr);
}

void CAPTAIN_TEST_CRTDECL operator delete[](void* ptr, const std::nothrow_t&) noexcept {
    std::free(ptr);
}

namespace {

using namespace captain;

int g_assertions = 0;

[[noreturn]] void fail_check(const char* expr, int line) {
    throw std::runtime_error(std::string("Check failed at line ") + std::to_string(line) + ": " + expr);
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

double compute_pcm_rms(const std::int16_t* samples, std::size_t count) {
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

std::int32_t compute_max_abs_pcm(const std::int16_t* samples, std::size_t count) noexcept {
    std::int32_t peak = 0;
    for (std::size_t i = 0u; i < count; ++i) {
        const std::int32_t s = static_cast<std::int32_t>(samples[i]);
        const std::int32_t abs_s = (s < 0) ? -s : s;
        if (abs_s > peak) {
            peak = abs_s;
        }
    }
    return peak;
}

void test_catalog_and_saturation_clamp() {
    const auto& themes = all_classic_chiptune_themes();
    CHECK(themes.size() == kClassicChiptuneThemeCount);
    static_assert(kClassicChiptuneThemeCount == 12u, "Expected 12 chiptune themes");

    const std::array<std::string_view, 12> expected_ids = {{
        "title_theme",
        "password_menu",
        "sao_paulo_match",
        "japan_youth_match",
        "world_youth_match",
        "brazil_final_match",
        "rival_duel_tension",
        "special_shot_climax",
        "halftime_tactics",
        "victory_fanfare",
        "defeat_reflect",
        "penalty_shootout"
    }};

    for (std::size_t i = 0u; i < themes.size(); ++i) {
        CHECK(static_cast<std::size_t>(themes[i]) == i);
        const std::string_view id = classic_chiptune_theme_id(themes[i]);
        CHECK(id == expected_ids[i]);
        const auto parsed = parse_classic_chiptune_theme(id);
        CHECK(parsed.has_value());
        CHECK(*parsed == themes[i]);
    }
    CHECK(!parse_classic_chiptune_theme("nonexistent_theme").has_value());
    CHECK(!parse_classic_chiptune_theme("").has_value());

    // Strict |pcm| <= 32767 saturation clamp tests (no -32768 allowed).
    CHECK(clamp_chiptune_pcm_i16(0) == 0);
    CHECK(clamp_chiptune_pcm_i16(32767) == 32767);
    CHECK(clamp_chiptune_pcm_i16(-32767) == -32767);
    CHECK(clamp_chiptune_pcm_i16(-32768) == -32767);
    CHECK(clamp_chiptune_pcm_i16(-100000) == -32767);
    CHECK(clamp_chiptune_pcm_i16(100000) == 32767);
}

void test_all_themes_digests_rms_and_zero_alloc() {
    constexpr std::size_t kOneSecondFrames = 44100u;
    std::vector<std::int16_t> pcm(kOneSecondFrames, 0);
    std::vector<std::int16_t> pcm_repeat(kOneSecondFrames, 0);

    std::set<std::uint64_t> digests;
    std::vector<std::pair<std::string_view, std::uint64_t>> digest_log;
    digest_log.reserve(kClassicChiptuneThemeCount);

    for (const ClassicChiptuneTheme theme : all_classic_chiptune_themes()) {
        std::size_t allocs_during_render = 0u;
        {
            ZeroAllocGuard guard;
            ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
            CHECK(seq.sample_rate() == 44100u);
            seq.play_theme(theme);
            CHECK(seq.is_playing());
            CHECK(seq.current_theme() == theme);

            // Render in steady 512-frame audio callback chunks to mimic real host audio thread.
            std::size_t offset = 0u;
            while (offset < kOneSecondFrames) {
                const std::size_t chunk = std::min<std::size_t>(512u, kOneSecondFrames - offset);
                seq.render_pcm_frames(pcm.data() + offset, chunk);
                offset += chunk;
            }
            allocs_during_render = guard.count();
        }
        CHECK(allocs_during_render == 0u);

        const std::int32_t peak = compute_max_abs_pcm(pcm.data(), pcm.size());
        CHECK(peak > 1500);
        CHECK(peak <= 32767);

        const double rms = compute_pcm_rms(pcm.data(), pcm.size());
        CHECK(rms >= 0.05);
        CHECK(rms <= 0.70);

        const std::uint64_t digest = fnv1a_64_pcm(pcm.data(), pcm.size());
        CHECK(digests.insert(digest).second); // Must be unique across all 12 themes.
        digest_log.emplace_back(classic_chiptune_theme_id(theme), digest);

        // Determinism check: rendering again from fresh state must yield bit-identical PCM.
        {
            ZeroAllocGuard guard;
            ClassicChiptuneSequencer seq2(kClassicChiptuneSampleRate);
            seq2.play_theme(theme);
            seq2.render_pcm_frames(pcm_repeat.data(), pcm_repeat.size());
            CHECK(guard.count() == 0u);
        }
        const std::uint64_t repeat_digest = fnv1a_64_pcm(pcm_repeat.data(), pcm_repeat.size());
        CHECK(repeat_digest == digest);
    }

    CHECK(digests.size() == kClassicChiptuneThemeCount);

    std::cout << "[digests]\n";
    for (const auto& [name, hash] : digest_log) {
        std::cout << "  " << name << "=0x"
                  << std::hex << std::uppercase << std::setw(16) << std::setfill('0') << hash
                  << std::dec << "\n";
    }
}

void test_seamless_loop_wrapping() {
    std::vector<std::int16_t> chunk(4096u, 0);

    for (const ClassicChiptuneTheme theme : all_classic_chiptune_themes()) {
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        const ChiptuneThemeInfo info = seq.theme_info(theme);
        CHECK(info.sample_rate == 44100u);
        CHECK(info.step_count == 64u);
        CHECK(info.total_samples > 44100u);
        CHECK(info.loop_samples > 44100u);

        std::size_t allocs = 0u;
        {
            ZeroAllocGuard guard;
            seq.play_theme(theme);
            const std::uint64_t target_samples = info.total_samples + info.loop_samples + 4096u;
            while (seq.samples_rendered() < target_samples) {
                const std::size_t to_render = static_cast<std::size_t>(
                    std::min<std::uint64_t>(chunk.size(), target_samples - seq.samples_rendered()));
                seq.render_pcm_frames(chunk.data(), to_render);
                CHECK(compute_max_abs_pcm(chunk.data(), to_render) <= 32767);
            }
            allocs = guard.count();
        }
        CHECK(allocs == 0u);
        CHECK(seq.loop_count() >= 2u);
        CHECK(compute_pcm_rms(chunk.data(), chunk.size()) >= 0.04);
    }
}

void test_crossfade_and_fade_out() {
    constexpr std::size_t kFadeFrames = 11025u; // 250 ms at 44100 Hz
    std::vector<std::int16_t> crossfaded(kFadeFrames, 0);
    std::vector<std::int16_t> pure_a(kFadeFrames, 0);
    std::vector<std::int16_t> pure_b(kFadeFrames, 0);
    std::vector<std::int16_t> post_fade(2048u, 0);
    std::vector<std::int16_t> stop_fade(4410u, 0);
    std::vector<std::int16_t> post_stop(512u, 0);

    {
        ClassicChiptuneSequencer a(kClassicChiptuneSampleRate);
        a.play_theme(ClassicChiptuneTheme::title_theme);
        a.render_pcm_frames(pure_a.data(), 4096u);
        a.render_pcm_frames(pure_a.data(), pure_a.size());

        ClassicChiptuneSequencer b(kClassicChiptuneSampleRate);
        b.play_theme(ClassicChiptuneTheme::brazil_final_match);
        b.render_pcm_frames(pure_b.data(), pure_b.size());
    }

    std::size_t allocs = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        seq.play_theme(ClassicChiptuneTheme::title_theme);
        seq.render_pcm_frames(crossfaded.data(), 4096u);

        seq.crossfade_to(ClassicChiptuneTheme::brazil_final_match, 250u);
        CHECK(seq.is_crossfading());
        CHECK(seq.current_theme() == ClassicChiptuneTheme::brazil_final_match);

        // Render half of crossfade, verify still crossfading.
        seq.render_pcm_frames(crossfaded.data(), kFadeFrames / 2u);
        CHECK(seq.is_crossfading());

        // Render remainder of crossfade, verify crossfade finishes cleanly.
        seq.render_pcm_frames(crossfaded.data() + (kFadeFrames / 2u), kFadeFrames - (kFadeFrames / 2u));
        CHECK(!seq.is_crossfading());
        CHECK(seq.is_playing());

        seq.render_pcm_frames(post_fade.data(), post_fade.size());

        // Fade out over 100 ms (4410 frames).
        seq.stop(100u);
        CHECK(seq.is_crossfading());
        seq.render_pcm_frames(stop_fade.data(), stop_fade.size());
        CHECK(!seq.is_crossfading());
        CHECK(!seq.is_playing());

        seq.render_pcm_frames(post_stop.data(), post_stop.size());
        allocs = guard.count();
    }
    CHECK(allocs == 0u);

    CHECK(compute_max_abs_pcm(crossfaded.data(), crossfaded.size()) <= 32767);
    const double mid_rms = compute_pcm_rms(crossfaded.data() + 3000u, 4000u);
    CHECK(mid_rms >= 0.05);
    CHECK(fnv1a_64_pcm(crossfaded.data(), crossfaded.size()) !=
          fnv1a_64_pcm(pure_a.data(), pure_a.size()));
    CHECK(fnv1a_64_pcm(crossfaded.data(), crossfaded.size()) !=
          fnv1a_64_pcm(pure_b.data(), pure_b.size()));

    CHECK(compute_pcm_rms(post_fade.data(), post_fade.size()) >= 0.05);
    CHECK(compute_max_abs_pcm(stop_fade.data(), stop_fade.size()) <= 32767);
    // Tail of fade-out should approach zero and post_stop must be completely silent.
    CHECK(compute_max_abs_pcm(stop_fade.data() + stop_fade.size() - 32u, 32u) <= 500);
    CHECK(compute_max_abs_pcm(post_stop.data(), post_stop.size()) == 0);
}

void test_ducking_q12_and_float() {
    constexpr std::size_t kFrames = 22050u;
    std::vector<std::int16_t> full_pcm(kFrames, 0);
    std::vector<std::int16_t> q12_duck_pcm(kFrames, 0);
    std::vector<std::int16_t> float_duck_pcm(kFrames, 0);
    std::vector<std::int16_t> zero_duck_pcm(2048u, 0);
    std::vector<std::int16_t> env_pcm(4410u, 0);

    std::size_t allocs = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer s_full(kClassicChiptuneSampleRate);
        s_full.play_theme(ClassicChiptuneTheme::sao_paulo_match);
        s_full.render_pcm_frames(full_pcm.data(), full_pcm.size());

        ClassicChiptuneSequencer s_q12(kClassicChiptuneSampleRate);
        s_q12.play_theme(ClassicChiptuneTheme::sao_paulo_match);
        s_q12.set_duck_factor_q12(1024u); // 25%
        CHECK(s_q12.duck_factor_q12() == 1024u);
        s_q12.render_pcm_frames(q12_duck_pcm.data(), q12_duck_pcm.size());

        ClassicChiptuneSequencer s_flt(kClassicChiptuneSampleRate);
        s_flt.play_theme(ClassicChiptuneTheme::sao_paulo_match);
        s_flt.set_duck_factor(0.5f); // 50%
        CHECK(s_flt.duck_factor_q12() == 2048u);
        s_flt.render_pcm_frames(float_duck_pcm.data(), float_duck_pcm.size());

        // Clamp/NaN safety checks
        s_flt.set_duck_factor(0.0f);
        CHECK(s_flt.duck_factor_q12() == 0u);
        s_flt.render_pcm_frames(zero_duck_pcm.data(), zero_duck_pcm.size());

        s_flt.set_duck_factor(std::numeric_limits<float>::quiet_NaN());
        CHECK(s_flt.duck_factor_q12() == kClassicChiptuneUnityQ12);

        // Timed envelope check: 20 ms hold at 1024 Q12, 80 ms release back to 4096.
        s_flt.trigger_duck_envelope(1024u, 20u, 80u);
        CHECK(s_flt.effective_duck_factor_q12() == 1024u);
        s_flt.render_pcm_frames(env_pcm.data(), 441u); // 10 ms (still in hold)
        CHECK(s_flt.effective_duck_factor_q12() == 1024u);
        s_flt.render_pcm_frames(env_pcm.data(), 2205u); // +50 ms (releasing)
        CHECK(s_flt.effective_duck_factor_q12() > 1024u);
        CHECK(s_flt.effective_duck_factor_q12() < 4096u);
        s_flt.render_pcm_frames(env_pcm.data(), 2205u); // +50 ms (fully recovered)
        CHECK(s_flt.effective_duck_factor_q12() == 4096u);

        allocs = guard.count();
    }
    CHECK(allocs == 0u);

    const double rms_full = compute_pcm_rms(full_pcm.data(), full_pcm.size());
    const double rms_q12 = compute_pcm_rms(q12_duck_pcm.data(), q12_duck_pcm.size());
    const double rms_flt = compute_pcm_rms(float_duck_pcm.data(), float_duck_pcm.size());

    CHECK(rms_full > 0.08);
    CHECK(std::abs((rms_q12 / rms_full) - 0.25) < 0.02);
    CHECK(std::abs((rms_flt / rms_full) - 0.50) < 0.02);
    CHECK(compute_max_abs_pcm(zero_duck_pcm.data(), zero_duck_pcm.size()) == 0);
}

void test_custom_pack_override_priority() {
    // 1. No pack loaded -> built-in chiptune
    CustomPackBgmOverrideMetadata meta{};
    CHECK(!should_use_custom_pack_bgm(meta));
    {
        const auto res = resolve_bgm_playback_source(ClassicChiptuneTheme::title_theme, meta);
        CHECK(!res.use_custom_pack);
        CHECK(res.source == BgmPlaybackSource::builtin_chiptune_sequencer);
    }

    // 2. Pack loaded with WAV override -> custom WAV takes precedence
    meta.pack_loaded = true;
    meta.pack_enabled = true;
    meta.theme_has_override = true;
    meta.allow_custom_bgm_overrides = true;
    meta.override_format = ClassicBgmSourceFormat::custom_wav;
    meta.pack_priority = 250;
    CHECK(should_use_custom_pack_bgm(meta));
    {
        const auto res = resolve_bgm_playback_source(ClassicChiptuneTheme::world_youth_match, meta);
        CHECK(res.use_custom_pack);
        CHECK(res.source == BgmPlaybackSource::custom_pack_wav);
        CHECK(res.effective_priority == 250);
    }

    // 3. OGG pack override -> custom OGG takes precedence
    meta.override_format = ClassicBgmSourceFormat::custom_ogg;
    CHECK(should_use_custom_pack_bgm(meta));
    {
        const auto res = resolve_bgm_playback_source(ClassicChiptuneTheme::brazil_final_match, meta);
        CHECK(res.use_custom_pack);
        CHECK(res.source == BgmPlaybackSource::custom_pack_ogg);
        CHECK(res.effective_priority == 250);
    }

    // 4. Disabled pack or user-disallowed overrides -> falls back to built-in chiptune
    meta.pack_enabled = false;
    CHECK(!should_use_custom_pack_bgm(meta));
    meta.pack_enabled = true;
    meta.allow_custom_bgm_overrides = false;
    CHECK(!should_use_custom_pack_bgm(meta));
    meta.allow_custom_bgm_overrides = true;
    meta.theme_has_override = false;
    CHECK(!should_use_custom_pack_bgm(meta));
    CHECK(should_use_custom_pack_bgm(true, true, ClassicBgmSourceFormat::custom_ogg, true));
    CHECK(!should_use_custom_pack_bgm(true, false, ClassicBgmSourceFormat::custom_wav, true));

    // 5. Sequencer yield integration with zero allocs
    std::vector<std::int16_t> buf(512u, 0);
    std::size_t allocs = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        seq.play_theme(ClassicChiptuneTheme::special_shot_climax);
        seq.set_yield_to_custom_pack(true);

        CustomPackBgmOverrideMetadata active_override{};
        active_override.pack_loaded = true;
        active_override.pack_enabled = true;
        active_override.theme_has_override = true;
        active_override.allow_custom_bgm_overrides = true;
        active_override.override_format = ClassicBgmSourceFormat::custom_ogg;
        active_override.pack_priority = 100;
        seq.set_custom_pack_override_metadata(active_override);
        CHECK(seq.is_overridden_by_custom_pack());
        seq.render_pcm_frames(buf.data(), buf.size());
        CHECK(compute_max_abs_pcm(buf.data(), buf.size()) == 0);

        // Clearing pack restores built-in chiptune immediately.
        active_override.pack_loaded = false;
        seq.set_custom_pack_override_metadata(active_override);
        CHECK(!seq.is_overridden_by_custom_pack());
        seq.render_pcm_frames(buf.data(), buf.size());
        CHECK(compute_max_abs_pcm(buf.data(), buf.size()) > 0);
        allocs = guard.count();
    }
    CHECK(allocs == 0u);
}

} // namespace

int main() {
    try {
        test_catalog_and_saturation_clamp();
        test_all_themes_digests_rms_and_zero_alloc();
        test_seamless_loop_wrapping();
        test_crossfade_and_fade_out();
        test_ducking_q12_and_float();
        test_custom_pack_override_priority();
        std::cout << "classic_chiptune_sequencer_tests: PASS ("
                  << g_assertions << " assertions, allocs=0 in render paths)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "classic_chiptune_sequencer_tests: FAIL: " << ex.what() << "\n";
        return 1;
    }
}
