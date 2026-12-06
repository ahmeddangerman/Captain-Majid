#include "captain/classic_chiptune_sequencer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <new>
#include <set>
#include <sstream>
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

void test_34_stage_director_and_urgency_tempo() {
    static_assert(std::is_trivially_copyable_v<ClassicBgmDirectorContext>,
                  "ClassicBgmDirectorContext must stay trivially copyable");
    static_assert(std::is_trivially_copyable_v<ClassicBgmDirectorDecision>,
                  "ClassicBgmDirectorDecision must stay trivially copyable");

    // Exhaustive 34-stage arc mapping during kickoff/field play
    for (std::uint8_t stage = 1u; stage <= 34u; ++stage) {
        ClassicBgmDirectorContext ctx{};
        ctx.stage_number = stage;
        ctx.phase = ClassicBgmMatchPhase::kickoff_or_field_play;
        ctx.clock_seconds_remaining = 180u;
        const ClassicBgmDirectorDecision d = select_classic_bgm_theme_for_context(ctx);
        CHECK(d.stage_valid);
        CHECK(!d.urgency_active);
        CHECK(d.tempo_scale_q12 == kClassicChiptuneUnityQ12);
        if (stage <= 6u) {
            CHECK(d.theme == ClassicChiptuneTheme::sao_paulo_match);
        } else if (stage <= 15u) {
            CHECK(d.theme == ClassicChiptuneTheme::japan_youth_match);
        } else if (stage <= 33u) {
            CHECK(d.theme == ClassicChiptuneTheme::world_youth_match);
        } else {
            CHECK(d.theme == ClassicChiptuneTheme::brazil_final_match);
        }
    }

    // Out-of-range stage clamping
    {
        ClassicBgmDirectorContext c0{};
        c0.stage_number = 0u;
        const auto d0 = select_classic_bgm_theme_for_context(c0);
        CHECK(!d0.stage_valid);
        CHECK(d0.theme == ClassicChiptuneTheme::sao_paulo_match);

        ClassicBgmDirectorContext c99{};
        c99.stage_number = 99u;
        const auto d99 = select_classic_bgm_theme_for_context(c99);
        CHECK(!d99.stage_valid);
        CHECK(d99.theme == ClassicChiptuneTheme::brazil_final_match);
    }

    // Match-phase overrides
    {
        ClassicBgmDirectorContext ctx{};
        ctx.stage_number = 20u;

        ctx.phase = ClassicBgmMatchPhase::title_screen;
        CHECK(select_classic_bgm_theme_for_context(ctx).theme == ClassicChiptuneTheme::title_theme);

        ctx.phase = ClassicBgmMatchPhase::password_menu;
        CHECK(select_classic_bgm_theme_for_context(ctx).theme == ClassicChiptuneTheme::password_menu);

        ctx.phase = ClassicBgmMatchPhase::rival_duel;
        CHECK(select_classic_bgm_theme_for_context(ctx).theme == ClassicChiptuneTheme::rival_duel_tension);

        ctx.phase = ClassicBgmMatchPhase::special_shot;
        CHECK(select_classic_bgm_theme_for_context(ctx).theme == ClassicChiptuneTheme::special_shot_climax);

        ctx.phase = ClassicBgmMatchPhase::halftime_tactics;
        CHECK(select_classic_bgm_theme_for_context(ctx).theme == ClassicChiptuneTheme::halftime_tactics);

        ctx.phase = ClassicBgmMatchPhase::penalty_shootout;
        CHECK(select_classic_bgm_theme_for_context(ctx).theme == ClassicChiptuneTheme::penalty_shootout);

        ctx.phase = ClassicBgmMatchPhase::victory_result;
        CHECK(select_classic_bgm_theme_for_context(ctx).theme == ClassicChiptuneTheme::victory_fanfare);

        ctx.phase = ClassicBgmMatchPhase::defeat_result;
        CHECK(select_classic_bgm_theme_for_context(ctx).theme == ClassicChiptuneTheme::defeat_reflect);
    }

    // Late-clock & sudden-death urgency tempo modulation
    {
        ClassicBgmDirectorContext ctx{};
        ctx.stage_number = 12u;
        ctx.phase = ClassicBgmMatchPhase::kickoff_or_field_play;
        ctx.clock_seconds_remaining = 55u;
        ctx.is_second_half_or_late = true;
        const auto late_push = select_classic_bgm_theme_for_context(ctx);
        CHECK(late_push.urgency_active);
        CHECK(late_push.tempo_scale_q12 > kClassicChiptuneUnityQ12);

        ctx.clock_seconds_remaining = 10u;
        const auto final_sec = select_classic_bgm_theme_for_context(ctx);
        CHECK(final_sec.urgency_active);
        CHECK(final_sec.tempo_scale_q12 > late_push.tempo_scale_q12);

        ctx.is_sudden_death = true;
        const auto sudden_death = select_classic_bgm_theme_for_context(ctx);
        CHECK(sudden_death.urgency_active);
        CHECK(sudden_death.tempo_scale_q12 >= final_sec.tempo_scale_q12);
    }

    // Zero-alloc sequencer director application + accelerated step timing verification
    std::vector<std::int16_t> buf(44100u, 0);
    std::vector<std::int16_t> fast_buf(44100u, 0);
    std::size_t allocs = 0u;
    std::uint16_t normal_step = 0u;
    std::uint16_t urgent_step = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq_norm(kClassicChiptuneSampleRate);
        ClassicBgmDirectorContext c_norm{};
        c_norm.stage_number = 10u;
        c_norm.phase = ClassicBgmMatchPhase::kickoff_or_field_play;
        c_norm.clock_seconds_remaining = 180u;
        const auto d_norm = seq_norm.apply_director_context(c_norm);
        CHECK(d_norm.theme == ClassicChiptuneTheme::japan_youth_match);
        CHECK(seq_norm.tempo_scale_q12() == kClassicChiptuneUnityQ12);
        seq_norm.render_pcm_frames(buf.data(), buf.size());
        normal_step = seq_norm.current_step_index();

        ClassicChiptuneSequencer seq_fast(kClassicChiptuneSampleRate);
        ClassicBgmDirectorContext c_fast = c_norm;
        c_fast.is_sudden_death = true;
        const auto d_fast = seq_fast.apply_director_context(c_fast);
        CHECK(d_fast.theme == ClassicChiptuneTheme::japan_youth_match);
        CHECK(d_fast.urgency_active);
        CHECK(seq_fast.tempo_scale_q12() > kClassicChiptuneUnityQ12);
        seq_fast.render_pcm_frames(fast_buf.data(), fast_buf.size());
        urgent_step = seq_fast.current_step_index();

        // Transition via director to rival duel & special shot -> crossfades cleanly with 0 allocs.
        c_fast.phase = ClassicBgmMatchPhase::rival_duel;
        seq_fast.apply_director_context(c_fast);
        CHECK(seq_fast.is_crossfading());
        CHECK(seq_fast.current_theme() == ClassicChiptuneTheme::rival_duel_tension);
        seq_fast.render_pcm_frames(fast_buf.data(), 4096u);

        c_fast.phase = ClassicBgmMatchPhase::special_shot;
        seq_fast.apply_director_context(c_fast);
        CHECK(seq_fast.current_theme() == ClassicChiptuneTheme::special_shot_climax);
        seq_fast.render_pcm_frames(fast_buf.data(), 4096u);

        allocs = guard.count();
    }
    CHECK(allocs == 0u);
    CHECK(urgent_step > normal_step);
    CHECK(fnv1a_64_pcm(buf.data(), buf.size()) != fnv1a_64_pcm(fast_buf.data(), fast_buf.size()));
}

void test_channel_mute_solo_and_voice_telemetry() {
    static_assert(std::is_trivially_copyable_v<ChiptuneChannelTelemetry>,
                  "ChiptuneChannelTelemetry must stay trivially copyable");
    static_assert(std::is_trivially_copyable_v<ChiptuneVoiceTelemetrySnapshot>,
                  "ChiptuneVoiceTelemetrySnapshot must stay trivially copyable");

    constexpr std::size_t kFrames = 22050u;
    std::vector<std::int16_t> buf(kFrames, 0);
    std::array<std::uint64_t, 4> solo_digests{};

    std::size_t allocs = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        seq.play_theme(ClassicChiptuneTheme::brazil_final_match);

        // Mute all 4 channels -> silent output, timing still advances, telemetry reflects mute.
        seq.set_channel_mute_mask(kChiptuneChannelMaskAll);
        CHECK(seq.effective_channel_mask() == 0u);
        seq.render_pcm_frames(buf.data(), buf.size());
        CHECK(compute_max_abs_pcm(buf.data(), buf.size()) == 0);
        const ChiptuneVoiceTelemetrySnapshot muted_snap = seq.voice_telemetry();
        CHECK(muted_snap.playing);
        CHECK(muted_snap.samples_rendered == kFrames);
        CHECK(muted_snap.effective_channel_mask == 0u);
        CHECK(!muted_snap.pulse1.audible);
        CHECK(!muted_snap.pulse2.audible);
        CHECK(!muted_snap.triangle.audible);
        CHECK(!muted_snap.noise.audible);

        // Solo each of the 4 channels independently and verify non-silent distinct output + telemetry.
        const std::array<ChiptuneChannelMask, 4> channels = {{
            ChiptuneChannelMask::pulse1,
            ChiptuneChannelMask::pulse2,
            ChiptuneChannelMask::triangle,
            ChiptuneChannelMask::noise
        }};
        for (std::size_t idx = 0u; idx < channels.size(); ++idx) {
            seq.reset();
            seq.play_theme(ClassicChiptuneTheme::brazil_final_match);
            seq.set_channel_solo(channels[idx], true);
            CHECK(seq.effective_channel_mask() == chiptune_channel_bit(channels[idx]));
            seq.render_pcm_frames(buf.data(), buf.size());
            CHECK(compute_pcm_rms(buf.data(), buf.size()) > 0.01);
            CHECK(compute_max_abs_pcm(buf.data(), buf.size()) <= 32767);
            solo_digests[idx] = fnv1a_64_pcm(buf.data(), buf.size());

            const ChiptuneVoiceTelemetrySnapshot snap = seq.voice_telemetry();
            CHECK(snap.solo_mask == chiptune_channel_bit(channels[idx]));
            CHECK(snap.effective_channel_mask == chiptune_channel_bit(channels[idx]));
            CHECK(snap.active_theme == ClassicChiptuneTheme::brazil_final_match);
            CHECK(snap.step_count == 64u);
        }

        // Mute overrides solo cleanly.
        seq.set_channel_solo_mask(0u);
        seq.set_channel_solo(ChiptuneChannelMask::pulse1, true);
        seq.set_channel_muted(ChiptuneChannelMask::pulse1, true);
        CHECK(seq.effective_channel_mask() == 0u);
        seq.render_pcm_frames(buf.data(), 1024u);
        CHECK(compute_max_abs_pcm(buf.data(), 1024u) == 0);

        allocs = guard.count();
    }
    CHECK(allocs == 0u);

    std::set<std::uint64_t> unique_solos(solo_digests.begin(), solo_digests.end());
    CHECK(unique_solos.size() == 4u);
}

void test_export_chiptune_manifest_json() {
    const std::string json1 = export_chiptune_manifest_json(kClassicChiptuneSampleRate);
    const std::string json2 = export_chiptune_manifest_json(kClassicChiptuneSampleRate);
    CHECK(!json1.empty());
    CHECK(json1 == json2);
    CHECK(json1.find("\"schema_version\": 1") != std::string::npos);
    CHECK(json1.find("\"sample_rate\": 44100") != std::string::npos);
    CHECK(json1.find("\"theme_count\": 12") != std::string::npos);
    CHECK(json1.find("\"sfx_count\": 16") != std::string::npos);
    CHECK(json1.find("\"sao_paulo\"") != std::string::npos);
    CHECK(json1.find("\"japan_youth\"") != std::string::npos);
    CHECK(json1.find("\"world_youth\"") != std::string::npos);
    CHECK(json1.find("\"brazil_final\"") != std::string::npos);
    for (const ClassicChiptuneTheme theme : all_classic_chiptune_themes()) {
        const std::string needle = std::string("\"") + std::string(classic_chiptune_theme_id(theme)) + "\"";
        CHECK(json1.find(needle) != std::string::npos);
    }
    for (const ClassicChiptuneSfxCue cue : all_classic_chiptune_sfx_cues()) {
        const std::string needle = std::string("\"") + std::string(classic_chiptune_sfx_id(cue)) + "\"";
        CHECK(json1.find(needle) != std::string::npos);
    }
}

void test_16_sfx_cues_and_bgm_ducking_mix() {
    static_assert(sizeof(ClassicChiptuneSequencer) <= 2048u,
                  "ClassicChiptuneSequencer must remain compact for Win32/analyze stack safety");
    static_assert(kClassicChiptuneSfxCueCount == 16u, "Expected 16 SFX cues");

    const std::array<std::string_view, 16> expected_sfx_ids = {{
        "cursor", "confirm", "cancel", "whistle_short",
        "whistle_long", "dribble", "pass", "tackle_clash",
        "special_charge", "shot_launch", "keeper_catch", "keeper_dive",
        "goal_roar", "post_clang", "trophy_fanfare", "menu_error"
    }};

    const auto& cues = all_classic_chiptune_sfx_cues();
    CHECK(cues.size() == 16u);
    for (std::size_t i = 0u; i < cues.size(); ++i) {
        CHECK(static_cast<std::size_t>(cues[i]) == i);
        const auto id = classic_chiptune_sfx_id(cues[i]);
        CHECK(id == expected_sfx_ids[i]);
        const auto parsed = parse_classic_chiptune_sfx(id);
        CHECK(parsed.has_value());
        CHECK(*parsed == cues[i]);
    }
    CHECK(!parse_classic_chiptune_sfx("invalid_sfx").has_value());

    // Render each of the 16 SFX cues standalone and verify distinctness, active RMS, |pcm| <= 32767, allocs == 0.
    constexpr std::size_t kSfxTestFrames = 36750u; // > 44 frames (833 ms) covers longest SFX cleanly
    std::vector<std::int16_t> sfx_pcm(kSfxTestFrames, 0);
    std::set<std::uint64_t> sfx_digests;

    for (const ClassicChiptuneSfxCue cue : cues) {
        std::fill(sfx_pcm.begin(), sfx_pcm.end(), std::int16_t{0});
        std::size_t active_samples = 0u;
        std::size_t allocs = 0u;
        {
            ZeroAllocGuard guard;
            ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
            seq.trigger_sfx(cue, kClassicChiptuneUnityQ12, false);
            CHECK(seq.active_sfx_count() == 1u);
            while (active_samples < kSfxTestFrames) {
                const std::size_t chunk = std::min<std::size_t>(735u, kSfxTestFrames - active_samples);
                const bool was_active = (seq.active_sfx_count() > 0u);
                seq.render_bgm_and_sfx_pcm_frames(sfx_pcm.data() + active_samples, chunk);
                if (was_active) {
                    active_samples += chunk;
                } else {
                    break;
                }
            }
            CHECK(seq.active_sfx_count() == 0u);
            allocs = guard.count();
        }
        CHECK(allocs == 0u);
        CHECK(active_samples > 0u);
        const std::int32_t peak = compute_max_abs_pcm(sfx_pcm.data(), active_samples);
        CHECK(peak > 1000);
        CHECK(peak <= 32767);
        CHECK(compute_pcm_rms(sfx_pcm.data(), active_samples) >= 0.03);
        CHECK(sfx_digests.insert(fnv1a_64_pcm(sfx_pcm.data(), kSfxTestFrames)).second);
    }
    CHECK(sfx_digests.size() == kClassicChiptuneSfxCueCount);

    // Verify render_bgm_and_sfx_pcm_frames matches render_pcm_frames bit-identically when no SFX is active.
    std::vector<std::int16_t> bgm_only(16384u, 0);
    std::vector<std::int16_t> bgm_plus_empty_sfx(16384u, 0);
    {
        ClassicChiptuneSequencer s1(kClassicChiptuneSampleRate);
        s1.play_theme(ClassicChiptuneTheme::world_youth_match);
        s1.render_pcm_frames(bgm_only.data(), bgm_only.size());

        ClassicChiptuneSequencer s2(kClassicChiptuneSampleRate);
        s2.play_theme(ClassicChiptuneTheme::world_youth_match);
        s2.render_bgm_and_sfx_pcm_frames(bgm_plus_empty_sfx.data(), bgm_plus_empty_sfx.size());
    }
    CHECK(fnv1a_64_pcm(bgm_only.data(), bgm_only.size()) ==
          fnv1a_64_pcm(bgm_plus_empty_sfx.data(), bgm_plus_empty_sfx.size()));

    // Simultaneous 8-voice SFX-over-BGM stress mix + voice stealing + automatic Q12 ducking.
    constexpr std::size_t kStressFrames = 32768u;
    std::vector<std::int16_t> stress_pcm(kStressFrames, 0);
    std::size_t stress_allocs = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        seq.play_theme(ClassicChiptuneTheme::brazil_final_match);
        seq.render_bgm_and_sfx_pcm_frames(stress_pcm.data(), 2048u);

        seq.trigger_sfx(ClassicChiptuneSfxCue::special_charge);
        seq.trigger_sfx(ClassicChiptuneSfxCue::shot_launch);
        seq.trigger_sfx(ClassicChiptuneSfxCue::goal_roar);
        seq.trigger_sfx(ClassicChiptuneSfxCue::post_clang);
        seq.trigger_sfx(ClassicChiptuneSfxCue::whistle_long);
        seq.trigger_sfx(ClassicChiptuneSfxCue::tackle_clash);
        seq.trigger_sfx(ClassicChiptuneSfxCue::trophy_fanfare);
        seq.trigger_sfx(ClassicChiptuneSfxCue::keeper_dive);
        CHECK(seq.active_sfx_count() == kClassicChiptuneMaxSfxPolyphony);
        // Trigger 9th voice -> steals oldest slot cleanly with 0 allocs.
        seq.trigger_sfx(ClassicChiptuneSfxCue::confirm);
        CHECK(seq.active_sfx_count() == kClassicChiptuneMaxSfxPolyphony);
        CHECK(seq.effective_duck_factor_q12() < kClassicChiptuneUnityQ12);
        CHECK(seq.voice_telemetry().active_sfx_count == kClassicChiptuneMaxSfxPolyphony);

        std::size_t off = 0u;
        while (off < kStressFrames) {
            const std::size_t n = std::min<std::size_t>(512u, kStressFrames - off);
            seq.render_bgm_and_sfx_pcm_frames(stress_pcm.data() + off, n);
            off += n;
        }
        stress_allocs = guard.count();
    }
    CHECK(stress_allocs == 0u);
    CHECK(compute_max_abs_pcm(stress_pcm.data(), stress_pcm.size()) <= 32767);
    CHECK(compute_pcm_rms(stress_pcm.data(), stress_pcm.size()) >= 0.10);

    const std::uint64_t stress_digest = fnv1a_64_pcm(stress_pcm.data(), stress_pcm.size());
    std::cout << "[sfx_stress_mix_digest]=0x"
              << std::hex << std::uppercase << std::setw(16) << std::setfill('0') << stress_digest
              << std::dec << "\n";
}

void test_loop_wrap_continuity_bounds() {
    constexpr std::size_t kPreWrap = 256u;
    constexpr std::size_t kPostWrap = 256u;
    constexpr std::size_t kWindow = kPreWrap + kPostWrap;
    std::vector<std::int16_t> scratch(4096u, 0);
    std::vector<std::int16_t> window(kWindow, 0);

    std::int32_t worst_wrap_delta = 0;

    for (const ClassicChiptuneTheme theme : all_classic_chiptune_themes()) {
        std::size_t allocs = 0u;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        const ChiptuneThemeInfo info = seq.theme_info(theme);
        CHECK(info.total_samples > kPreWrap);

        {
            ZeroAllocGuard guard;
            seq.play_theme(theme);
            const std::uint64_t pre_target = info.total_samples - kPreWrap;
            while (seq.samples_rendered() < pre_target) {
                const std::size_t step = static_cast<std::size_t>(
                    std::min<std::uint64_t>(scratch.size(), pre_target - seq.samples_rendered()));
                seq.render_pcm_frames(scratch.data(), step);
            }
            seq.render_pcm_frames(window.data(), kWindow);
            allocs = guard.count();
        }
        CHECK(allocs == 0u);
        CHECK(seq.loop_count() >= 1u);
        CHECK(compute_max_abs_pcm(window.data(), window.size()) <= 32767);
        CHECK(compute_pcm_rms(window.data() + kPreWrap, kPostWrap) >= 0.03);

        const std::int32_t wrap_delta = std::abs(
            static_cast<std::int32_t>(window[kPreWrap]) -
            static_cast<std::int32_t>(window[kPreWrap - 1u]));
        if (wrap_delta > worst_wrap_delta) {
            worst_wrap_delta = wrap_delta;
        }
        // Bounded step-edge continuity: no rail-to-rail pop/DC jump across loop wrap.
        CHECK(wrap_delta <= 14000);
    }

    std::cout << "[loop_wrap_max_delta]=" << worst_wrap_delta << " (bound<=14000)\n";
}

std::int64_t compute_dc_mean_i64(const std::int16_t* samples, std::size_t count) noexcept {
    if (samples == nullptr || count == 0u) {
        return 0;
    }
    std::int64_t sum = 0;
    for (std::size_t i = 0u; i < count; ++i) {
        sum += static_cast<std::int64_t>(samples[i]);
    }
    return sum / static_cast<std::int64_t>(count);
}

std::uint32_t read_le32_bytes(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8u) |
           (static_cast<std::uint32_t>(p[2]) << 16u) |
           (static_cast<std::uint32_t>(p[3]) << 24u);
}

std::uint16_t read_le16_bytes(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(p[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[1]) << 8u);
}

void test_ambient_crowd_envelopes_and_zero_alloc() {
    static_assert(std::is_trivially_copyable_v<detail::CrowdEnvelopeState>,
                  "CrowdEnvelopeState must stay trivially copyable");

    const std::array<ClassicCrowdEnvelopeKind, 5> active_kinds = {{
        ClassicCrowdEnvelopeKind::idle_murmur,
        ClassicCrowdEnvelopeKind::kickoff_buzz,
        ClassicCrowdEnvelopeKind::near_shot_gasp,
        ClassicCrowdEnvelopeKind::goal_swell,
        ClassicCrowdEnvelopeKind::penalty_tension
    }};

    CHECK(classic_crowd_envelope_id(ClassicCrowdEnvelopeKind::off) == "off");
    CHECK(classic_crowd_envelope_id(ClassicCrowdEnvelopeKind::idle_murmur) == "idle_murmur");
    CHECK(classic_crowd_envelope_id(ClassicCrowdEnvelopeKind::kickoff_buzz) == "kickoff_buzz");
    CHECK(classic_crowd_envelope_id(ClassicCrowdEnvelopeKind::near_shot_gasp) == "near_shot_gasp");
    CHECK(classic_crowd_envelope_id(ClassicCrowdEnvelopeKind::goal_swell) == "goal_swell");
    CHECK(classic_crowd_envelope_id(ClassicCrowdEnvelopeKind::penalty_tension) == "penalty_tension");

    constexpr std::size_t kCrowdFrames = 22050u; // 500 ms
    std::vector<std::int16_t> pcm(kCrowdFrames, 0);
    std::set<std::uint64_t> digests;

    for (const ClassicCrowdEnvelopeKind kind : active_kinds) {
        std::size_t allocs = 0u;
        {
            ZeroAllocGuard guard;
            ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
            seq.set_crowd_gain_percent(100u);
            CHECK(seq.crowd_gain_q12() == kClassicChiptuneUnityQ12);
            seq.set_crowd_envelope(kind, 1500u);
            CHECK(seq.crowd_envelope() == kind);
            seq.render_bgm_and_sfx_pcm_frames(pcm.data(), pcm.size());
            allocs = guard.count();
        }
        CHECK(allocs == 0u);
        CHECK(compute_max_abs_pcm(pcm.data(), pcm.size()) <= 32767);
        CHECK(compute_pcm_rms(pcm.data(), pcm.size()) >= 0.005);
        CHECK(std::abs(compute_dc_mean_i64(pcm.data(), pcm.size())) <= 64);
        CHECK(digests.insert(fnv1a_64_pcm(pcm.data(), pcm.size())).second);
    }
    CHECK(digests.size() == active_kinds.size());

    // Crowd + BGM + SFX simultaneous layered mix at 50% crowd gain, allocs == 0.
    std::vector<std::int16_t> mix_pcm(16384u, 0);
    std::size_t mix_allocs = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        seq.play_theme(ClassicChiptuneTheme::world_youth_match);
        seq.set_crowd_gain_percent(50u);
        CHECK(seq.crowd_gain_q12() == 2048u);
        seq.set_crowd_envelope(ClassicCrowdEnvelopeKind::goal_swell, 2000u);
        seq.trigger_sfx(ClassicChiptuneSfxCue::goal_roar);
        seq.render_bgm_and_sfx_pcm_frames(mix_pcm.data(), mix_pcm.size());
        mix_allocs = guard.count();
    }
    CHECK(mix_allocs == 0u);
    CHECK(compute_max_abs_pcm(mix_pcm.data(), mix_pcm.size()) <= 32767);
    CHECK(compute_pcm_rms(mix_pcm.data(), mix_pcm.size()) >= 0.08);
}

void test_urgency_tempo_ramp_and_wav_header() {
    // 1. Urgency tempo ramp verification
    std::vector<std::int16_t> ramp_buf(11025u, 0);
    std::size_t allocs = 0u;
    std::uint16_t mid_tempo = 0u;
    std::uint16_t end_tempo = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        seq.play_theme(ClassicChiptuneTheme::japan_youth_match);
        CHECK(seq.tempo_scale_q12() == kClassicChiptuneUnityQ12);
        seq.trigger_urgency_ramp(22050u, 4710u); // 500 ms smooth ramp
        CHECK(seq.is_tempo_ramping());

        seq.render_bgm_and_sfx_pcm_frames(ramp_buf.data(), ramp_buf.size()); // 250 ms
        CHECK(seq.is_tempo_ramping());
        mid_tempo = seq.tempo_scale_q12();

        seq.render_bgm_and_sfx_pcm_frames(ramp_buf.data(), ramp_buf.size()); // +250 ms
        CHECK(!seq.is_tempo_ramping());
        end_tempo = seq.tempo_scale_q12();
        allocs = guard.count();
    }
    CHECK(allocs == 0u);
    CHECK(mid_tempo > kClassicChiptuneUnityQ12);
    CHECK(mid_tempo < 4710u);
    CHECK(end_tempo == 4710u);

    // 2. WAV PCM16 mono serialization header helper verification
    std::array<std::uint8_t, kWavPcm16HeaderBytes> hdr{};
    constexpr std::size_t kFiveSecSamples = 220500u;
    CHECK(encode_wav_pcm16_mono_header(hdr, 44100u, kFiveSecSamples));
    CHECK(std::memcmp(hdr.data(), "RIFF", 4u) == 0);
    CHECK(read_le32_bytes(hdr.data() + 4u) == 36u + static_cast<std::uint32_t>(kFiveSecSamples * 2u));
    CHECK(std::memcmp(hdr.data() + 8u, "WAVE", 4u) == 0);
    CHECK(std::memcmp(hdr.data() + 12u, "fmt ", 4u) == 0);
    CHECK(read_le32_bytes(hdr.data() + 16u) == 16u);
    CHECK(read_le16_bytes(hdr.data() + 20u) == 1u);     // PCM
    CHECK(read_le16_bytes(hdr.data() + 22u) == 1u);     // Mono
    CHECK(read_le32_bytes(hdr.data() + 24u) == 44100u); // Sample rate
    CHECK(read_le32_bytes(hdr.data() + 28u) == 88200u); // Byte rate
    CHECK(read_le16_bytes(hdr.data() + 32u) == 2u);     // Block align
    CHECK(read_le16_bytes(hdr.data() + 34u) == 16u);    // Bits per sample
    CHECK(std::memcmp(hdr.data() + 36u, "data", 4u) == 0);
    CHECK(read_le32_bytes(hdr.data() + 40u) == static_cast<std::uint32_t>(kFiveSecSamples * 2u));

    // Atomic error rejection on invalid sample rate or 32-bit RIFF size overflow
    const auto saved_hdr = hdr;
    CHECK(!encode_wav_pcm16_mono_header(hdr, 0u, 100u));
    CHECK(hdr == saved_hdr);
    CHECK(!encode_wav_pcm16_mono_header(hdr, 44100u, static_cast<std::size_t>(0x80000000ULL)));
    CHECK(hdr == saved_hdr);
}

void test_12_themes_5sec_soak_dc_and_digests() {
    constexpr std::size_t kFiveSecFrames = 44100u * 5u; // 220,500 frames per theme
    constexpr std::size_t kChunkFrames = 1024u;
    std::vector<std::int16_t> chunk(kChunkFrames, 0);
    std::set<std::uint64_t> soak_digests;
    std::int64_t max_abs_dc_mean = 0;

    std::cout << "[soak_5s_digests]\n";
    for (const ClassicChiptuneTheme theme : all_classic_chiptune_themes()) {
        std::uint64_t digest = 0xCBF29CE484222325ULL;
        std::int64_t sample_sum = 0;
        std::int32_t peak_abs = 0;
        double sum_sq = 0.0;
        std::size_t rendered = 0u;
        std::size_t allocs = 0u;

        {
            ZeroAllocGuard guard;
            ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
            seq.play_theme(theme);
            while (rendered < kFiveSecFrames) {
                const std::size_t n = std::min<std::size_t>(kChunkFrames, kFiveSecFrames - rendered);
                seq.render_pcm_frames(chunk.data(), n);
                for (std::size_t i = 0u; i < n; ++i) {
                    const std::int16_t s = chunk[i];
                    const std::int32_t abs_s = (s < 0) ? -static_cast<std::int32_t>(s) : static_cast<std::int32_t>(s);
                    if (abs_s > peak_abs) {
                        peak_abs = abs_s;
                    }
                    sample_sum += static_cast<std::int64_t>(s);
                    const double v = static_cast<double>(s) / 32768.0;
                    sum_sq += v * v;

                    const std::uint16_t raw = static_cast<std::uint16_t>(s);
                    digest ^= static_cast<std::uint8_t>(raw & 0xFFu);
                    digest *= 0x100000001B3ULL;
                    digest ^= static_cast<std::uint8_t>((raw >> 8u) & 0xFFu);
                    digest *= 0x100000001B3ULL;
                }
                rendered += n;
            }
            allocs = guard.count();
        }

        CHECK(allocs == 0u);
        CHECK(rendered == kFiveSecFrames);
        CHECK(peak_abs > 1500);
        CHECK(peak_abs <= 32767);
        const double rms = std::sqrt(sum_sq / static_cast<double>(kFiveSecFrames));
        CHECK(rms >= 0.04);
        CHECK(rms <= 0.70);

        const std::int64_t dc_mean = sample_sum / static_cast<std::int64_t>(kFiveSecFrames);
        const std::int64_t abs_dc_mean = (dc_mean < 0) ? -dc_mean : dc_mean;
        if (abs_dc_mean > max_abs_dc_mean) {
            max_abs_dc_mean = abs_dc_mean;
        }
        CHECK(abs_dc_mean <= 64);
        CHECK(soak_digests.insert(digest).second);

        std::cout << "  " << classic_chiptune_theme_id(theme) << "=0x"
                  << std::hex << std::uppercase << std::setw(16) << std::setfill('0') << digest
                  << std::dec << " dc_mean=" << dc_mean << "\n";
    }
    CHECK(soak_digests.size() == kClassicChiptuneThemeCount);
    std::cout << "[soak_5s_max_abs_dc_mean]=" << max_abs_dc_mean << " (bound<=64)\n";
}

void test_6_match_stingers_and_bgm_duck_restore() {
    static_assert(sizeof(ClassicChiptuneSequencer) <= 2048u,
                  "ClassicChiptuneSequencer must remain compact for Win32/analyze stack safety");
    static_assert(kClassicChiptuneStingerCount == 6u, "Expected 6 match stingers");

    const std::array<std::string_view, 6> expected_ids = {{
        "goal_sting",
        "whistle_break",
        "level_up_jingle",
        "stage_clear_chime",
        "password_valid_chime",
        "rival_intro_sting"
    }};

    const auto& stingers = all_classic_chiptune_stingers();
    CHECK(stingers.size() == 6u);
    for (std::size_t i = 0u; i < stingers.size(); ++i) {
        CHECK(static_cast<std::size_t>(stingers[i]) == i);
        CHECK(classic_chiptune_stinger_id(stingers[i]) == expected_ids[i]);
        const auto parsed = parse_classic_chiptune_stinger(expected_ids[i]);
        CHECK(parsed.has_value());
        CHECK(*parsed == stingers[i]);
    }
    CHECK(!parse_classic_chiptune_stinger("nonexistent_stinger").has_value());

    // Render each stinger standalone -> distinct digests, healthy RMS, |pcm| <= 32767, allocs == 0.
    constexpr std::size_t kStingerFrames = 66150u; // 1.5s covers all stingers
    std::vector<std::int16_t> pcm(kStingerFrames, 0);
    std::set<std::uint64_t> digests;
    for (const ClassicChiptuneStinger stinger : stingers) {
        std::fill(pcm.begin(), pcm.end(), std::int16_t{0});
        std::size_t active_samples = 0u;
        std::size_t allocs = 0u;
        {
            ZeroAllocGuard guard;
            ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
            seq.trigger_stinger(stinger, kClassicChiptuneUnityQ12, false);
            CHECK(seq.is_stinger_active());
            CHECK(seq.current_stinger() == stinger);
            while (active_samples < kStingerFrames) {
                const std::size_t chunk = std::min<std::size_t>(512u, kStingerFrames - active_samples);
                const bool was_active = seq.is_stinger_active();
                seq.render_bgm_and_sfx_pcm_frames(pcm.data() + active_samples, chunk);
                if (was_active) {
                    active_samples += chunk;
                } else {
                    break;
                }
            }
            CHECK(!seq.is_stinger_active());
            allocs = guard.count();
        }
        CHECK(allocs == 0u);
        CHECK(active_samples > 10000u);
        CHECK(compute_max_abs_pcm(pcm.data(), active_samples) <= 32767);
        CHECK(compute_pcm_rms(pcm.data(), active_samples) >= 0.04);
        CHECK(digests.insert(fnv1a_64_pcm(pcm.data(), kStingerFrames)).second);
    }
    CHECK(digests.size() == 6u);

    // Stinger over active BGM: ducks BGM cleanly and smoothly restores volume/phase after finish.
    std::vector<std::int16_t> mix_buf(44100u, 0);
    std::size_t mix_allocs = 0u;
    std::uint16_t ducked_q12 = 4096u;
    std::uint16_t restored_q12 = 0u;
    std::uint64_t rendered_before = 0u;
    std::uint64_t rendered_after = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        seq.play_theme(ClassicChiptuneTheme::sao_paulo_match);
        seq.render_bgm_and_sfx_pcm_frames(mix_buf.data(), 4410u);
        rendered_before = seq.samples_rendered();

        seq.trigger_stinger(ClassicChiptuneStinger::goal_sting);
        CHECK(seq.is_stinger_active());
        ducked_q12 = seq.effective_duck_factor_q12();

        // Render 1.8s (covers ~1.05s stinger + 0.26s release)
        seq.render_bgm_and_sfx_pcm_frames(mix_buf.data(), 44100u);
        seq.render_bgm_and_sfx_pcm_frames(mix_buf.data(), 35280u);
        CHECK(!seq.is_stinger_active());
        restored_q12 = seq.effective_duck_factor_q12();
        rendered_after = seq.samples_rendered();
        mix_allocs = guard.count();
    }
    CHECK(mix_allocs == 0u);
    CHECK(ducked_q12 <= 1024u);
    CHECK(restored_q12 == kClassicChiptuneUnityQ12);
    CHECK(rendered_after == rendered_before + 44100u + 35280u); // BGM phase kept advancing continuously
}

void test_custom_pack_track_mask_and_pause_fade() {
    // 1. Per-theme custom_pack_track_mask selective override
    CustomPackBgmOverrideMetadata meta{};
    meta.pack_loaded = true;
    meta.pack_enabled = true;
    meta.allow_custom_bgm_overrides = true;
    meta.override_format = ClassicBgmSourceFormat::custom_ogg;
    meta.pack_priority = 300;
    meta.custom_pack_track_mask =
        classic_chiptune_theme_mask_bit(ClassicChiptuneTheme::title_theme) |
        classic_chiptune_theme_mask_bit(ClassicChiptuneTheme::brazil_final_match);

    CHECK(should_use_custom_pack_bgm(ClassicChiptuneTheme::title_theme, meta));
    CHECK(should_use_custom_pack_bgm(ClassicChiptuneTheme::brazil_final_match, meta));
    CHECK(!should_use_custom_pack_bgm(ClassicChiptuneTheme::sao_paulo_match, meta));
    CHECK(!should_use_custom_pack_bgm(ClassicChiptuneTheme::japan_youth_match, meta));

    const auto res_title = resolve_bgm_playback_source(ClassicChiptuneTheme::title_theme, meta);
    CHECK(res_title.use_custom_pack);
    CHECK(res_title.source == BgmPlaybackSource::custom_pack_ogg);
    CHECK(res_title.effective_priority == 300);

    const auto res_sp = resolve_bgm_playback_source(ClassicChiptuneTheme::sao_paulo_match, meta);
    CHECK(!res_sp.use_custom_pack);
    CHECK(res_sp.source == BgmPlaybackSource::builtin_chiptune_sequencer);

    std::vector<std::int16_t> buf(2205u, 0);
    std::size_t allocs = 0u;
    std::uint64_t paused_samples_start = 0u;
    std::uint64_t paused_samples_end = 0u;
    std::uint16_t paused_step_start = 0u;
    std::uint16_t paused_step_end = 0u;
    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        seq.set_custom_pack_override_metadata(meta);
        seq.set_yield_to_custom_pack(true);

        // Overridden theme yields silence; non-overridden theme renders built-in chiptune.
        seq.play_theme(ClassicChiptuneTheme::title_theme);
        CHECK(seq.is_overridden_by_custom_pack());
        seq.render_pcm_frames(buf.data(), 512u);
        CHECK(compute_max_abs_pcm(buf.data(), 512u) == 0);

        seq.play_theme(ClassicChiptuneTheme::sao_paulo_match);
        CHECK(!seq.is_overridden_by_custom_pack());
        seq.render_pcm_frames(buf.data(), 512u);
        CHECK(compute_max_abs_pcm(buf.data(), 512u) > 0);

        // Toggle override mask dynamically with 0 allocs
        seq.set_theme_custom_pack_override(ClassicChiptuneTheme::sao_paulo_match, true);
        CHECK(seq.is_theme_overridden_by_custom_pack(ClassicChiptuneTheme::sao_paulo_match));
        seq.set_theme_custom_pack_override(ClassicChiptuneTheme::sao_paulo_match, false);
        CHECK(!seq.is_theme_overridden_by_custom_pack(ClassicChiptuneTheme::sao_paulo_match));

        // 2. Smooth pause-with-fade envelope (50 ms = 2205 frames at 44100 Hz)
        seq.set_paused_with_fade(true, 50u);
        CHECK(seq.is_paused());
        CHECK(seq.is_pause_fading());
        seq.render_pcm_frames(buf.data(), 1100u); // mid-fade
        CHECK(seq.is_pause_fading());
        CHECK(seq.pause_gain_q12() > 0u && seq.pause_gain_q12() < kClassicChiptuneUnityQ12);

        seq.render_pcm_frames(buf.data(), 1105u); // fade completes
        CHECK(!seq.is_pause_fading());
        CHECK(seq.pause_gain_q12() == 0u);

        // While paused, BGM step & sample cursor freeze cleanly and output is silent.
        paused_samples_start = seq.samples_rendered();
        paused_step_start = seq.current_step_index();
        seq.render_pcm_frames(buf.data(), 1024u);
        CHECK(compute_max_abs_pcm(buf.data(), 1024u) == 0);
        paused_samples_end = seq.samples_rendered();
        paused_step_end = seq.current_step_index();

        // Resume with 50 ms fade-in
        seq.set_paused_with_fade(false, 50u);
        CHECK(!seq.is_paused());
        CHECK(seq.is_pause_fading());
        seq.render_pcm_frames(buf.data(), 2205u);
        CHECK(!seq.is_pause_fading());
        CHECK(seq.pause_gain_q12() == kClassicChiptuneUnityQ12);
        CHECK(seq.samples_rendered() == paused_samples_end + 2205u);

        allocs = guard.count();
    }
    CHECK(allocs == 0u);
    CHECK(paused_samples_start == paused_samples_end);
    CHECK(paused_step_start == paused_step_end);
}

void test_combined_12_theme_6_stinger_16_sfx_crowd_soak() {
    constexpr std::size_t kChunk = 1024u;
    std::vector<std::int16_t> chunk(kChunk, 0);
    std::uint64_t soak_digest = 0xCBF29CE484222325ULL;
    std::int32_t peak_abs = 0;
    double sum_sq = 0.0;
    std::size_t total_frames = 0u;
    std::size_t allocs = 0u;

    const auto& themes = all_classic_chiptune_themes();
    const auto& stingers = all_classic_chiptune_stingers();
    const auto& sfx_cues = all_classic_chiptune_sfx_cues();
    const std::array<ClassicCrowdEnvelopeKind, 5> crowd_modes = {{
        ClassicCrowdEnvelopeKind::idle_murmur,
        ClassicCrowdEnvelopeKind::kickoff_buzz,
        ClassicCrowdEnvelopeKind::near_shot_gasp,
        ClassicCrowdEnvelopeKind::goal_swell,
        ClassicCrowdEnvelopeKind::penalty_tension
    }};

    {
        ZeroAllocGuard guard;
        ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
        seq.set_crowd_gain_percent(45u);
        seq.play_theme(themes[0u]);

        for (std::size_t cycle = 0u; cycle < 24u; ++cycle) {
            const ClassicChiptuneTheme th = themes[cycle % themes.size()];
            seq.crossfade_to(th, 80u);
            seq.set_crowd_envelope(crowd_modes[cycle % crowd_modes.size()], 900u);
            if ((cycle % 4u) == 0u) {
                seq.trigger_stinger(stingers[(cycle / 4u) % stingers.size()]);
            }
            seq.trigger_sfx(sfx_cues[cycle % sfx_cues.size()]);
            seq.trigger_sfx(sfx_cues[(cycle * 3u + 5u) % sfx_cues.size()]);
            if (cycle == 12u) {
                seq.trigger_urgency_ramp(8192u, 4710u);
            }
            if (cycle == 18u) {
                seq.set_paused_with_fade(true, 20u);
                seq.render_bgm_and_sfx_pcm_frames(chunk.data(), kChunk);
                for (std::size_t i = 0u; i < kChunk; ++i) {
                    const std::int16_t s = chunk[i];
                    const std::int32_t a = (s < 0) ? -static_cast<std::int32_t>(s) : static_cast<std::int32_t>(s);
                    if (a > peak_abs) peak_abs = a;
                    const double v = static_cast<double>(s) / 32768.0;
                    sum_sq += v * v;
                    const std::uint16_t u = static_cast<std::uint16_t>(s);
                    soak_digest ^= static_cast<std::uint8_t>(u & 0xFFu);
                    soak_digest *= 0x100000001B3ULL;
                    soak_digest ^= static_cast<std::uint8_t>((u >> 8u) & 0xFFu);
                    soak_digest *= 0x100000001B3ULL;
                }
                total_frames += kChunk;
                seq.set_paused_with_fade(false, 20u);
            }

            // Render 8 chunks (~185 ms) per cycle -> total ~4.6s covering all 12 themes, 6 stingers, 16 SFX, 5 crowd modes
            for (std::size_t b = 0u; b < 8u; ++b) {
                seq.render_bgm_and_sfx_pcm_frames(chunk.data(), kChunk);
                for (std::size_t i = 0u; i < kChunk; ++i) {
                    const std::int16_t s = chunk[i];
                    const std::int32_t a = (s < 0) ? -static_cast<std::int32_t>(s) : static_cast<std::int32_t>(s);
                    if (a > peak_abs) peak_abs = a;
                    const double v = static_cast<double>(s) / 32768.0;
                    sum_sq += v * v;
                    const std::uint16_t u = static_cast<std::uint16_t>(s);
                    soak_digest ^= static_cast<std::uint8_t>(u & 0xFFu);
                    soak_digest *= 0x100000001B3ULL;
                    soak_digest ^= static_cast<std::uint8_t>((u >> 8u) & 0xFFu);
                    soak_digest *= 0x100000001B3ULL;
                }
                total_frames += kChunk;
            }
        }
        allocs = guard.count();
    }

    CHECK(allocs == 0u);
    CHECK(total_frames == (24u * 8u + 1u) * kChunk);
    CHECK(peak_abs > 5000);
    CHECK(peak_abs <= 32767);
    const double rms = std::sqrt(sum_sq / static_cast<double>(total_frames));
    CHECK(rms >= 0.08);
    CHECK(rms <= 0.75);

    std::cout << "[combined_soak_digest]=0x"
              << std::hex << std::uppercase << std::setw(16) << std::setfill('0') << soak_digest
              << std::dec << " frames=" << total_frames << " peak=" << peak_abs << "\n";
}

bool write_pcm16_mono_wav_file(
    const std::filesystem::path& wav_path,
    const std::vector<std::int16_t>& pcm,
    std::uint32_t sample_rate) {
    std::array<std::uint8_t, kWavPcm16HeaderBytes> header{};
    if (!encode_wav_pcm16_mono_header(header, sample_rate, pcm.size())) {
        return false;
    }
    std::ofstream out(wav_path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
    for (std::int16_t s : pcm) {
        const std::uint16_t raw = static_cast<std::uint16_t>(s);
        const char le[2] = {
            static_cast<char>(raw & 0xFFu),
            static_cast<char>((raw >> 8u) & 0xFFu)
        };
        out.write(le, 2);
    }
    return static_cast<bool>(out);
}

int run_export_wav_dir(const std::filesystem::path& out_dir) {
    std::error_code ec{};
    if (out_dir.empty() || !std::filesystem::exists(out_dir, ec) ||
        !std::filesystem::is_directory(out_dir, ec)) {
        std::cerr << "Error: --export-wav-dir requires an existing directory: "
                  << out_dir.string() << "\n";
        return 1;
    }

    struct ExportEntry {
        std::string_view kind;
        std::string_view id;
        std::string filename;
        std::size_t sample_count = 0u;
        std::size_t file_bytes = 0u;
        double rms = 0.0;
        std::int32_t peak_abs = 0;
        std::uint64_t digest = 0u;
    };

    std::vector<ExportEntry> entries;
    entries.reserve(kClassicChiptuneThemeCount + kClassicChiptuneStingerCount);

    ClassicChiptuneSequencer seq(kClassicChiptuneSampleRate);
    std::vector<std::int16_t> pcm;

    for (const ClassicChiptuneTheme theme : all_classic_chiptune_themes()) {
        const ChiptuneThemeInfo info = seq.theme_info(theme);
        const std::size_t n = static_cast<std::size_t>(info.total_samples);
        pcm.assign(n, std::int16_t{0});
        seq.reset();
        seq.play_theme(theme);
        seq.render_pcm_frames(pcm.data(), pcm.size());

        const std::string_view id = classic_chiptune_theme_id(theme);
        const std::string filename = std::string(id) + ".wav";
        if (!write_pcm16_mono_wav_file(out_dir / filename, pcm, kClassicChiptuneSampleRate)) {
            std::cerr << "Error: failed to write WAV file: " << filename << "\n";
            return 1;
        }
        entries.push_back(ExportEntry{
            "theme",
            id,
            filename,
            pcm.size(),
            kWavPcm16HeaderBytes + pcm.size() * 2u,
            compute_pcm_rms(pcm.data(), pcm.size()),
            compute_max_abs_pcm(pcm.data(), pcm.size()),
            fnv1a_64_pcm(pcm.data(), pcm.size())
        });
    }

    for (const ClassicChiptuneStinger stinger : all_classic_chiptune_stingers()) {
        pcm.clear();
        seq.reset();
        seq.trigger_stinger(stinger, kClassicChiptuneUnityQ12, false);
        std::array<std::int16_t, 512> chunk{};
        while (seq.is_stinger_active() && pcm.size() < kClassicChiptuneSampleRate * 5u) {
            seq.render_bgm_and_sfx_pcm_frames(chunk.data(), chunk.size());
            pcm.insert(pcm.end(), chunk.begin(), chunk.end());
        }
        // Append brief 1024-sample tail so envelope decay finishes cleanly.
        seq.render_bgm_and_sfx_pcm_frames(chunk.data(), chunk.size());
        pcm.insert(pcm.end(), chunk.begin(), chunk.end());
        seq.render_bgm_and_sfx_pcm_frames(chunk.data(), chunk.size());
        pcm.insert(pcm.end(), chunk.begin(), chunk.end());

        const std::string_view id = classic_chiptune_stinger_id(stinger);
        const std::string filename = std::string(id) + ".wav";
        if (!write_pcm16_mono_wav_file(out_dir / filename, pcm, kClassicChiptuneSampleRate)) {
            std::cerr << "Error: failed to write WAV file: " << filename << "\n";
            return 1;
        }
        entries.push_back(ExportEntry{
            "stinger",
            id,
            filename,
            pcm.size(),
            kWavPcm16HeaderBytes + pcm.size() * 2u,
            compute_pcm_rms(pcm.data(), pcm.size()),
            compute_max_abs_pcm(pcm.data(), pcm.size()),
            fnv1a_64_pcm(pcm.data(), pcm.size())
        });
    }

    std::cout << "{\n";
    std::cout << "  \"sample_rate\": " << kClassicChiptuneSampleRate << ",\n";
    std::cout << "  \"theme_count\": " << kClassicChiptuneThemeCount << ",\n";
    std::cout << "  \"stinger_count\": " << kClassicChiptuneStingerCount << ",\n";
    std::cout << "  \"total_files\": " << entries.size() << ",\n";
    std::cout << "  \"files\": [\n";
    for (std::size_t i = 0u; i < entries.size(); ++i) {
        const auto& e = entries[i];
        std::cout << "    {"
                  << "\"kind\": \"" << e.kind << "\", "
                  << "\"id\": \"" << e.id << "\", "
                  << "\"filename\": \"" << e.filename << "\", "
                  << "\"sample_count\": " << e.sample_count << ", "
                  << "\"file_bytes\": " << e.file_bytes << ", "
                  << "\"rms\": " << std::fixed << std::setprecision(6) << e.rms << ", "
                  << "\"peak_abs\": " << e.peak_abs << ", "
                  << "\"fnv1a_64\": \"0x" << std::hex << std::uppercase << std::setw(16)
                  << std::setfill('0') << e.digest << std::dec << "\""
                  << "}";
        if (i + 1u < entries.size()) {
            std::cout << ",";
        }
        std::cout << "\n";
    }
    std::cout << "  ]\n";
    std::cout << "}\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc > 1) {
            const std::string_view arg1(argv[1]);
            if (arg1 == "--export-manifest" && argc == 2) {
                std::cout << export_chiptune_manifest_json(kClassicChiptuneSampleRate);
                return 0;
            }
            if (arg1 == "--export-wav-dir" && argc == 3) {
                return run_export_wav_dir(std::filesystem::path(argv[2]));
            }
            std::cerr << "Usage: classic_chiptune_sequencer_tests [--export-manifest | --export-wav-dir <existing_dir>]\n";
            return 2;
        }

        test_catalog_and_saturation_clamp();
        test_all_themes_digests_rms_and_zero_alloc();
        test_seamless_loop_wrapping();
        test_crossfade_and_fade_out();
        test_ducking_q12_and_float();
        test_custom_pack_override_priority();
        test_34_stage_director_and_urgency_tempo();
        test_channel_mute_solo_and_voice_telemetry();
        test_export_chiptune_manifest_json();
        test_16_sfx_cues_and_bgm_ducking_mix();
        test_loop_wrap_continuity_bounds();
        test_ambient_crowd_envelopes_and_zero_alloc();
        test_urgency_tempo_ramp_and_wav_header();
        test_12_themes_5sec_soak_dc_and_digests();
        test_6_match_stingers_and_bgm_duck_restore();
        test_custom_pack_track_mask_and_pause_fade();
        test_combined_12_theme_6_stinger_16_sfx_crowd_soak();
        std::cout << "classic_chiptune_sequencer_tests: PASS ("
                  << g_assertions << " assertions, allocs=0 in render paths)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "classic_chiptune_sequencer_tests: FAIL: " << ex.what() << "\n";
        return 1;
    }
}
