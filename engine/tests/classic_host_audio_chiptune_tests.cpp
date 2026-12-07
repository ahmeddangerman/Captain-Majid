// Live NES chiptune (ClassicChiptuneHostBridge) default-on integration tests for
// engine/src/classic_host_audio.hpp: one audible BGM source, --no-audio silence,
// --audio-pack override mask, discrete cue routing, allocs=0 steady path, int16
// clamping, Replay Theater scrub, and captain.classic.chiptune_self_check.v1.
#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_chiptune_host_bridge.hpp"
#include "../src/classic_host_audio.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// ---------------------------------------------------------------------------
// Global allocation counter (steady-path allocs=0 proof).
// ---------------------------------------------------------------------------
namespace {
std::atomic<std::size_t> g_alloc_count{0u};
std::atomic<bool> g_count_allocs{false};
} // namespace

#if defined(_MSC_VER)
#define CMJ_TEST_NEW_ANNOTATION _Ret_notnull_ _Post_writable_byte_size_(size)
#else
#define CMJ_TEST_NEW_ANNOTATION
#endif

CMJ_TEST_NEW_ANNOTATION void* operator new(std::size_t size) {
    if (g_count_allocs.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1u, std::memory_order_relaxed);
    }
    void* p = std::malloc(size == 0u ? 1u : size);
    if (p == nullptr) {
        throw std::bad_alloc();
    }
    return p;
}

CMJ_TEST_NEW_ANNOTATION void* operator new[](std::size_t size) {
    if (g_count_allocs.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1u, std::memory_order_relaxed);
    }
    void* p = std::malloc(size == 0u ? 1u : size);
    if (p == nullptr) {
        throw std::bad_alloc();
    }
    return p;
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {

using namespace captain;

int g_assertions = 0;
int g_groups = 0;

[[noreturn]] void fail(const std::string& msg, int line) {
    throw std::runtime_error("Assertion failed at line " + std::to_string(line) + ": " + msg);
}

#define CHECK(cond)                     \
    do {                                \
        ++g_assertions;                 \
        if (!(cond)) {                  \
            fail(#cond, __LINE__);      \
        }                               \
    } while (false)

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

void append_le16(std::vector<std::uint8_t>& buf, std::uint16_t v) {
    buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void append_le32(std::vector<std::uint8_t>& buf, std::uint32_t v) {
    for (unsigned shift = 0u; shift < 32u; shift += 8u) {
        buf.push_back(static_cast<std::uint8_t>((v >> shift) & 0xFFu));
    }
}

void append_tag(std::vector<std::uint8_t>& buf, const char (&tag)[5]) {
    for (std::size_t i = 0u; i < 4u; ++i) {
        buf.push_back(static_cast<std::uint8_t>(tag[i]));
    }
}

std::vector<std::uint8_t> build_wav_mono16(std::uint32_t sample_rate, std::size_t sample_count, std::int16_t amplitude) {
    std::vector<std::uint8_t> out;
    append_tag(out, "RIFF");
    append_le32(out, 0u);
    append_tag(out, "WAVE");
    append_tag(out, "fmt ");
    append_le32(out, 16u);
    append_le16(out, 1u);
    append_le16(out, 1u);
    append_le32(out, sample_rate);
    append_le32(out, sample_rate * 2u);
    append_le16(out, 2u);
    append_le16(out, 16u);
    append_tag(out, "data");
    append_le32(out, static_cast<std::uint32_t>(sample_count * 2u));
    for (std::size_t i = 0u; i < sample_count; ++i) {
        const std::int16_t s = ((i / 32u) % 2u == 0u) ? amplitude : static_cast<std::int16_t>(-amplitude);
        std::uint16_t raw = 0u;
        std::memcpy(&raw, &s, sizeof(raw));
        append_le16(out, raw);
    }
    const std::uint32_t riff = static_cast<std::uint32_t>(out.size() - 8u);
    for (unsigned k = 0u; k < 4u; ++k) {
        out[4u + k] = static_cast<std::uint8_t>((riff >> (k * 8u)) & 0xFFu);
    }
    return out;
}

struct TempDir {
    std::filesystem::path dir;
    explicit TempDir(const std::string& prefix) {
        const auto stamp = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        dir = std::filesystem::temp_directory_path() / (prefix + "_" + std::to_string(stamp));
        std::filesystem::create_directories(dir);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

void write_bytes(const std::filesystem::path& path, const std::vector<std::uint8_t>& data) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("cannot create " + path.string());
    }
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

void write_text(const std::filesystem::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("cannot create " + path.string());
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

// Heap-held fixture keeping test frames small for /analyze:stacksize16384.
struct Rig {
    std::unique_ptr<ClassicAudioMixer> mixer = std::make_unique<ClassicAudioMixer>();
    std::unique_ptr<ClassicHostAudioEngine> engine = std::make_unique<ClassicHostAudioEngine>();
    std::unique_ptr<MatchRuntimeState> state = std::make_unique<MatchRuntimeState>();
    std::unique_ptr<ClassicMatchFlowState> flow = std::make_unique<ClassicMatchFlowState>();

    Rig() {
        state->last_sequence = 1u;
        state->session.phase = FieldSessionPhase::control_ready;
        state->session.current.clock.remaining = 180u;
        state->session.current.field.side = 0u;
        flow->stage = ClassicMatchFlowStage::playing;
        flow->period = ClassicMatchPeriod::first_half;
    }

    ClassicChiptuneBgmTrack sync(bool boss = false, bool allow_boss = false, bool story = false) {
        return engine->sync_match_audio(*state, *flow, story, std::nullopt, boss, allow_boss, *mixer);
    }

    std::vector<std::int16_t> render(std::size_t frames) {
        std::vector<std::int16_t> pcm(frames * 2u, 0);
        engine->render_frames(*mixer, pcm.data(), frames);
        return pcm;
    }
};

bool any_nonzero(const std::vector<std::int16_t>& pcm) {
    return std::any_of(pcm.begin(), pcm.end(), [](std::int16_t s) { return s != 0; });
}

bool all_zero(const std::vector<std::int16_t>& pcm) {
    return !any_nonzero(pcm);
}

bool within_limit(const std::vector<std::int16_t>& pcm) {
    return std::all_of(pcm.begin(), pcm.end(), [](std::int16_t s) { return s >= -32767 && s <= 32767; });
}

std::uint32_t expected_mask(std::initializer_list<std::string_view> names) {
    std::vector<std::string_view> v(names);
    std::uint32_t mask = 0u;
    if (!build_custom_pack_track_mask_from_cue_names(v.data(), v.size(), mask)) {
        throw std::runtime_error("expected_mask: unknown cue name");
    }
    return mask;
}

// ---------------------------------------------------------------------------
// 1. Default-on: the live bridge owns chiptune BGM, legacy contracts preserved.
// ---------------------------------------------------------------------------
void test_default_on_single_bgm_source() {
    ++g_groups;
    Rig a;
    CHECK(a.engine->live_chiptune_enabled());
    CHECK(a.engine->live_chiptune_status().sync_tick_count == 0u);
    CHECK(!a.engine->live_chiptune_owns_bgm());

    CHECK(a.sync() == ClassicChiptuneBgmTrack::play_first_half);
    // Legacy director state is unchanged for existing callers/tests.
    CHECK(a.engine->synth().current_bgm_track() == ClassicChiptuneBgmTrack::play_first_half);
    const auto st = a.engine->live_chiptune_status();
    CHECK(st.sync_tick_count == 1u);
    CHECK(st.active_bgm_theme == ClassicChiptuneTheme::sao_paulo_match);
    CHECK(st.bgm_source == BgmPlaybackSource::builtin_chiptune_sequencer);
    CHECK(!st.bgm_overridden_by_custom_pack);
    CHECK(st.custom_pack_track_mask == 0u);
    CHECK(a.engine->live_chiptune_owns_bgm());

    const auto pcm_live = a.render(4096u);
    CHECK(any_nonzero(pcm_live));
    CHECK(within_limit(pcm_live));

    // Same snapshot with the bridge disabled: legacy-only output differs.
    Rig b;
    b.engine->set_live_chiptune_enabled(false);
    (void)b.sync();
    CHECK(b.engine->live_chiptune_status().sync_tick_count == 0u);
    CHECK(!b.engine->live_chiptune_owns_bgm());
    const auto pcm_legacy = b.render(4096u);
    CHECK(any_nonzero(pcm_legacy));
    CHECK(pcm_live != pcm_legacy);

    // Deterministic: a second default rig renders byte-identical PCM.
    Rig c;
    (void)c.sync();
    CHECK(c.render(4096u) == pcm_live);

    // 34-stage arc through the real host snapshot (flow.original.stage 0..33).
    struct StageCase {
        std::uint8_t stage_index;
        ClassicChiptuneTheme theme;
    };
    const std::array<StageCase, 6> stages{{
        {0u, ClassicChiptuneTheme::sao_paulo_match},
        {5u, ClassicChiptuneTheme::sao_paulo_match},
        {6u, ClassicChiptuneTheme::japan_youth_match},
        {15u, ClassicChiptuneTheme::world_youth_match},
        {32u, ClassicChiptuneTheme::world_youth_match},
        {33u, ClassicChiptuneTheme::brazil_final_match},
    }};
    for (const auto& sc : stages) {
        a.flow->original.stage = sc.stage_index;
        ++a.state->last_sequence;
        (void)a.sync();
        CHECK(a.engine->live_chiptune_status().active_bgm_theme == sc.theme);
        CHECK(a.engine->live_chiptune_owns_bgm());
    }

    // Flow-state mapping of the pure snapshot builder.
    Rig m;
    auto in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, false, false);
    CHECK(in.stage_number == 1u && in.period == 1u && in.clock_seconds_remaining == 180u);
    CHECK(in.flow_state == ClassicHostMatchFlowState::field_play);
    m.state->session.current.clock.remaining = 0u;
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, false, false);
    CHECK(in.clock_seconds_remaining == 180u); // stopped clock is not urgency
    m.state->session.current.clock.remaining = 12u;
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, false, false);
    CHECK(in.clock_seconds_remaining == 12u);
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, true, true);
    CHECK(in.flow_state == ClassicHostMatchFlowState::rival_duel && in.is_boss_or_rival_match);
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, true, false);
    CHECK(in.flow_state == ClassicHostMatchFlowState::field_play && !in.is_boss_or_rival_match);
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, true, false, false);
    CHECK(in.flow_state == ClassicHostMatchFlowState::halftime_tactics);
    m.flow->period = ClassicMatchPeriod::extra_second_half;
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, false, false);
    CHECK(in.period == 4u && in.flow_state == ClassicHostMatchFlowState::extra_time);
    m.flow->period = ClassicMatchPeriod::second_half;
    m.state->session.special_move_context.emplace();
    m.state->session.special_move_context->menu.emplace();
    m.state->session.special_move_context->menu->stage = SpecialMoveMenuStage::choosing;
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, false, false);
    CHECK(in.period == 2u && in.flow_state == ClassicHostMatchFlowState::special_shot_cinematic);
    m.state->session.special_move_context.reset();
    m.flow->stage = ClassicMatchFlowStage::interval;
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, false, false);
    CHECK(in.flow_state == ClassicHostMatchFlowState::halftime_tactics);
    m.flow->stage = ClassicMatchFlowStage::penalties;
    m.state->session.original_penalty.emplace();
    m.state->session.original_penalty->stage = ClassicOriginalPenaltyStage::sudden_death_presentation;
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, false, false);
    CHECK(in.period == 5u && in.flow_state == ClassicHostMatchFlowState::penalty_shootout && in.is_sudden_death);
    m.state->session.original_penalty.reset();
    m.flow->stage = ClassicMatchFlowStage::finished;
    m.state->session.score = MatchScoreContext{2u, 1u, 0u};
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, false, false);
    CHECK(in.flow_state == ClassicHostMatchFlowState::victory_result && in.goal_diff == 1);
    m.state->session.score = MatchScoreContext{0u, 3u, 0u};
    in = ClassicHostAudioEngine::build_live_chiptune_frame_input(*m.state, *m.flow, false, false, false);
    CHECK(in.flow_state == ClassicHostMatchFlowState::defeat_result && in.goal_diff == -3);

    // Live result themes through the full sync path.
    ++m.state->last_sequence;
    (void)m.sync();
    CHECK(m.engine->live_chiptune_status().active_bgm_theme == ClassicChiptuneTheme::defeat_reflect);
}

// ---------------------------------------------------------------------------
// 2. --no-audio stays 100% silent; mute and zero master silence the bridge too.
// ---------------------------------------------------------------------------
void test_no_audio_and_mute_silence() {
    ++g_groups;
    Rig na;
    na.mixer->set_headless_silent(true);
    (void)na.sync();
    for (std::size_t bit = 1u; bit < kClassicHostAudioEventCount; ++bit) {
        na.engine->dispatch_live_cue(static_cast<ClassicHostAudioEventKind>(bit), *na.mixer);
    }
    na.engine->play_sfx(ClassicChiptuneSfx::crowd_roar_swell, *na.mixer);
    na.engine->play_sfx(ClassicChiptuneSfx::whistle_long, *na.mixer);
    na.engine->trigger_bgm_duck(45u, 2662, 8u);
    std::vector<std::int16_t> pcm(8192u, std::int16_t{0x55});
    na.engine->render_frames(*na.mixer, pcm.data(), 4096u);
    CHECK(all_zero(pcm));
    const auto st = na.engine->live_chiptune_status();
    CHECK(st.sync_tick_count == 0u);
    CHECK(st.active_sfx_count == 0u);
    CHECK(!st.stinger_active);
    CHECK(st.active_crowd == ClassicCrowdEnvelopeKind::off);
    CHECK(!na.engine->live_chiptune_owns_bgm());
    CHECK(na.engine->synth().active_sfx_count() == 0u);

    // Mute: bridge owns BGM but output is exact silence; toggle clears live voices.
    Rig mu;
    (void)mu.sync();
    mu.engine->dispatch_live_cue(ClassicHostAudioEventKind::goal_scored, *mu.mixer);
    CHECK(mu.engine->live_chiptune_status().stinger_active);
    CHECK(mu.engine->live_chiptune_status().active_sfx_count > 0u);
    ClassicHostAudioEngine::toggle_mute_with_feedback(*mu.mixer, *mu.engine);
    CHECK(mu.mixer->is_muted());
    CHECK(!mu.engine->live_chiptune_status().stinger_active);
    CHECK(mu.engine->live_chiptune_status().active_sfx_count == 0u);
    mu.engine->dispatch_live_cue(ClassicHostAudioEventKind::level_up, *mu.mixer);
    CHECK(!mu.engine->live_chiptune_status().stinger_active);
    CHECK(all_zero(mu.render(2048u)));
    ClassicHostAudioEngine::toggle_mute_with_feedback(*mu.mixer, *mu.engine);
    CHECK(!mu.mixer->is_muted());
    CHECK(any_nonzero(mu.render(2048u)));

    // Zero master volume.
    mu.mixer->set_master_volume(0.0f);
    CHECK(all_zero(mu.render(1024u)));
    mu.mixer->set_master_volume(1.0f);

    // Zero BGM + SFX sliders: bridge advances but is not mixed.
    mu.mixer->set_bgm_volume(0.0f);
    mu.mixer->set_sfx_volume(0.0f);
    mu.engine->dispatch_live_cue(ClassicHostAudioEventKind::stage_clear, *mu.mixer);
    CHECK(all_zero(mu.render(2048u)));
}

// ---------------------------------------------------------------------------
// 3. --audio-pack WAV overrides build custom_pack_track_mask; one BGM source.
// ---------------------------------------------------------------------------
void test_custom_pack_override_mask() {
    ++g_groups;
    TempDir tmp("cmj_live_chiptune_pack");
    write_bytes(tmp.dir / "home.wav", build_wav_mono16(44100u, 8192u, 9000));
    write_bytes(tmp.dir / "victory.wav", build_wav_mono16(44100u, 8192u, 8000));
    write_bytes(tmp.dir / "whistle.wav", build_wav_mono16(44100u, 2048u, 12000));
    write_bytes(tmp.dir / "tension.wav", build_wav_mono16(44100u, 8192u, 7000));
    write_text(tmp.dir / "audio_pack.json", R"({
        "format_version": 1,
        "pack_name": "LiveChiptuneMask",
        "track_overrides": {
            "home_possession_bgm": { "path": "home.wav", "loop_start_sample": 0 },
            "victory_result_bgm": { "path": "victory.wav", "loop_start_sample": 0 },
            "referee_whistle_short": { "path": "whistle.wav" }
        }
    })");
    write_text(tmp.dir / "tension_pack.json", R"({
        "format_version": 1,
        "pack_name": "TensionOnly",
        "track_overrides": {
            "penalty_area_tension_bgm": { "path": "tension.wav", "loop_start_sample": 0 }
        }
    })");

    Rig r;
    r.mixer->load_audio_pack(tmp.dir / "audio_pack.json");
    const std::uint32_t want = expected_mask(
        {"bgm_sao_paulo", "bgm_japan_youth", "bgm_world_youth", "bgm_brazil_final", "bgm_victory"});
    CHECK(classic_live_chiptune_custom_pack_mask(*r.mixer) == want);

    // First half, home possession: WAV BGM plays, both chiptune BGMs yield.
    (void)r.sync();
    CHECK(r.mixer->current_bgm() == ClassicAudioCue::home_possession_bgm);
    CHECK(r.engine->synth().current_bgm_track() == ClassicChiptuneBgmTrack::none);
    auto st = r.engine->live_chiptune_status();
    CHECK(st.custom_pack_track_mask == want);
    CHECK(st.bgm_overridden_by_custom_pack);
    CHECK(st.bgm_source == BgmPlaybackSource::custom_pack_wav);
    CHECK(!r.engine->live_chiptune_owns_bgm());
    CHECK(any_nonzero(r.render(2048u)));

    // Second half: legacy director picks tension (not overridden) -> WAV stops;
    // bridge field theme is still masked, so the legacy procedural track fills in.
    r.flow->period = ClassicMatchPeriod::second_half;
    ++r.state->last_sequence;
    (void)r.sync();
    CHECK(!r.mixer->current_bgm().has_value());
    CHECK(r.engine->synth().current_bgm_track() == ClassicChiptuneBgmTrack::second_half);
    CHECK(!r.engine->live_chiptune_owns_bgm());
    CHECK(any_nonzero(r.render(2048u)));

    // Halftime: not overridden anywhere -> live bridge owns BGM again.
    r.flow->stage = ClassicMatchFlowStage::interval;
    ++r.state->last_sequence;
    (void)r.sync();
    st = r.engine->live_chiptune_status();
    CHECK(st.active_bgm_theme == ClassicChiptuneTheme::halftime_tactics);
    CHECK(!st.bgm_overridden_by_custom_pack);
    CHECK(r.engine->live_chiptune_owns_bgm());

    // Victory result: WAV victory BGM wins.
    r.flow->stage = ClassicMatchFlowStage::finished;
    r.state->session.score = MatchScoreContext{1u, 0u, 0u};
    ++r.state->last_sequence;
    (void)r.sync();
    CHECK(r.mixer->current_bgm() == ClassicAudioCue::victory_result_bgm);
    st = r.engine->live_chiptune_status();
    CHECK(st.active_bgm_theme == ClassicChiptuneTheme::victory_fanfare);
    CHECK(st.bgm_overridden_by_custom_pack);
    CHECK(!r.engine->live_chiptune_owns_bgm());

    // WAV override replaces only the SFX layer of a live cue; crowd layer stays.
    const std::size_t mixer_sfx_before = r.mixer->active_sfx_count();
    r.engine->dispatch_live_cue(ClassicHostAudioEventKind::whistle_kickoff, *r.mixer);
    CHECK(r.mixer->active_sfx_count() == mixer_sfx_before + 1u);
    CHECK(r.engine->live_chiptune_status().active_sfx_count == 0u);
    CHECK(r.engine->live_chiptune_status().active_crowd == ClassicCrowdEnvelopeKind::kickoff_buzz);

    // Clearing the pack restores the default-on bridge BGM at the next sync.
    r.mixer->clear_audio_pack();
    r.flow->stage = ClassicMatchFlowStage::playing;
    r.flow->period = ClassicMatchPeriod::first_half;
    r.state->session.score.reset();
    ++r.state->last_sequence;
    (void)r.sync();
    CHECK(r.engine->live_chiptune_status().custom_pack_track_mask == 0u);
    CHECK(r.engine->live_chiptune_owns_bgm());

    // Cue without a bridge theme equivalent: dynamic bit while its WAV is audible.
    Rig t;
    t.mixer->load_audio_pack(tmp.dir / "tension_pack.json");
    CHECK(classic_live_chiptune_custom_pack_mask(*t.mixer) == 0u);
    t.flow->period = ClassicMatchPeriod::second_half;
    (void)t.sync();
    CHECK(t.mixer->current_bgm() == ClassicAudioCue::penalty_area_tension_bgm);
    st = t.engine->live_chiptune_status();
    CHECK(st.custom_pack_track_mask == classic_chiptune_theme_mask_bit(ClassicChiptuneTheme::sao_paulo_match));
    CHECK(!t.engine->live_chiptune_owns_bgm());

    // Atomic mask builder rejects unknown names without touching output.
    const std::array<std::string_view, 2> bad{{"bgm_halftime", "bgm_unknown"}};
    std::uint32_t untouched = 0x1234u;
    CHECK(!build_custom_pack_track_mask_from_cue_names(bad.data(), bad.size(), untouched));
    CHECK(untouched == 0x1234u);
}

// ---------------------------------------------------------------------------
// 4. Every discrete gameplay/UI cue routes through the bridge (no doubled SFX).
// ---------------------------------------------------------------------------
void test_discrete_cue_routing() {
    ++g_groups;
    for (std::size_t bit = 1u; bit < kClassicHostAudioEventCount; ++bit) {
        const auto ev = static_cast<ClassicHostAudioEventKind>(bit);
        Rig r;
        (void)r.sync();
        r.mixer->set_bgm_volume(0.0f);
        const auto before = r.engine->live_chiptune_status();
        CHECK(before.active_crowd == ClassicCrowdEnvelopeKind::idle_murmur);
        const std::size_t legacy_before = r.engine->synth().active_sfx_count();
        r.engine->dispatch_live_cue(ev, *r.mixer);
        const auto after = r.engine->live_chiptune_status();
        const bool reacted = after.active_sfx_count > 0u || after.stinger_active ||
            after.active_crowd != before.active_crowd;
        CHECK(reacted);
        // Full live path never voices the legacy synth (no doubled SFX layer).
        CHECK(r.engine->synth().active_sfx_count() == legacy_before);
        const auto pcm = r.render(2048u);
        CHECK(any_nonzero(pcm));
        CHECK(within_limit(pcm));
    }

    Rig g;
    (void)g.sync();
    g.engine->dispatch_live_cue(ClassicHostAudioEventKind::goal_scored, *g.mixer);
    auto st = g.engine->live_chiptune_status();
    CHECK(st.stinger_active && st.active_sfx_count >= 1u);
    CHECK(st.active_crowd == ClassicCrowdEnvelopeKind::goal_swell);
    CHECK(st.effective_duck_q12 < kClassicChiptuneUnityQ12);
    for (const auto ev : {ClassicHostAudioEventKind::whistle_halftime, ClassicHostAudioEventKind::level_up,
                          ClassicHostAudioEventKind::stage_clear, ClassicHostAudioEventKind::rival_intro,
                          ClassicHostAudioEventKind::password_valid}) {
        Rig s;
        (void)s.sync();
        s.engine->dispatch_live_cue(ev, *s.mixer);
        CHECK(s.engine->live_chiptune_status().stinger_active);
    }

    // Legacy play_sfx route: legacy voice + bridge stinger/crowd layer only.
    Rig l;
    (void)l.sync();
    l.engine->play_sfx(ClassicChiptuneSfx::crowd_roar_swell, *l.mixer);
    st = l.engine->live_chiptune_status();
    CHECK(l.engine->synth().active_sfx_count() == 1u);
    CHECK(st.active_sfx_count == 0u);
    CHECK(st.stinger_active);
    CHECK(st.active_crowd == ClassicCrowdEnvelopeKind::goal_swell);
    Rig n;
    (void)n.sync();
    n.engine->play_sfx(ClassicChiptuneSfx::net_swish, *n.mixer);
    CHECK(n.engine->synth().active_sfx_count() == 1u);
    CHECK(!n.engine->live_chiptune_status().stinger_active);
    CHECK(n.engine->live_chiptune_status().active_sfx_count == 0u);
    n.engine->play_sfx(ClassicChiptuneSfx::whistle_long, *n.mixer);
    CHECK(n.engine->live_chiptune_status().stinger_active); // halftime whistle_break
    Rig f;
    f.flow->stage = ClassicMatchFlowStage::finished;
    (void)f.sync();
    f.engine->stop_live_chiptune_voices();
    f.engine->play_sfx(ClassicChiptuneSfx::whistle_long, *f.mixer);
    CHECK(!f.engine->live_chiptune_status().stinger_active); // fulltime has no stinger

    // Gameplay transitions inside sync_match_audio forward their stinger/crowd layers.
    Rig k;
    k.flow->stage = ClassicMatchFlowStage::interval;
    (void)k.sync();
    ++k.state->last_sequence;
    k.flow->stage = ClassicMatchFlowStage::playing;
    (void)k.sync(); // interval -> playing: short whistle
    CHECK(k.engine->live_chiptune_status().active_crowd == ClassicCrowdEnvelopeKind::kickoff_buzz);
    ++k.state->last_sequence;
    k.state->session.score = MatchScoreContext{0u, 0u, 0u};
    (void)k.sync();
    ++k.state->last_sequence;
    k.state->session.score = MatchScoreContext{1u, 0u, 0u};
    (void)k.sync(); // goal
    CHECK(k.engine->live_chiptune_status().stinger_active);
    CHECK(k.engine->live_chiptune_status().active_crowd == ClassicCrowdEnvelopeKind::goal_swell);

    // Disabled bridge: live cues fall back to the legacy procedural synth.
    Rig d;
    d.engine->set_live_chiptune_enabled(false);
    (void)d.sync();
    d.engine->dispatch_live_cue(ClassicHostAudioEventKind::pass_kick, *d.mixer);
    CHECK(d.engine->synth().active_sfx_count() == 1u);
    CHECK(d.engine->live_chiptune_status().active_sfx_count == 0u);
    d.engine->dispatch_live_cue(ClassicHostAudioEventKind::level_up, *d.mixer);
    CHECK(!d.engine->live_chiptune_status().stinger_active);
}

// ---------------------------------------------------------------------------
// 5. Steady path performs zero heap allocations.
// ---------------------------------------------------------------------------
void test_steady_path_zero_allocs() {
    ++g_groups;
    Rig r;
    (void)r.sync();
    std::vector<std::int16_t> pcm(735u * 2u, 0);
    for (int i = 0; i < 8; ++i) {
        r.engine->render_frames(*r.mixer, pcm.data(), 735u);
    }
    const ClassicHostAudioFrameInput live_in =
        ClassicHostAudioEngine::build_live_chiptune_frame_input(*r.state, *r.flow, false, false, false);
    const std::array<ClassicHostAudioEventKind, 6> cues{{
        ClassicHostAudioEventKind::pass_kick, ClassicHostAudioEventKind::dribble_step,
        ClassicHostAudioEventKind::tackle_clash, ClassicHostAudioEventKind::keeper_catch,
        ClassicHostAudioEventKind::goal_scored, ClassicHostAudioEventKind::near_shot_miss,
    }};
    (void)r.engine->sync_live_chiptune(live_in, *r.mixer);
    r.engine->dispatch_live_cue(cues[0], *r.mixer);

    g_alloc_count.store(0u);
    g_count_allocs.store(true);
    for (std::size_t i = 0u; i < 240u; ++i) {
        (void)r.engine->sync_live_chiptune(live_in, *r.mixer);
        if ((i % 20u) == 0u) {
            r.engine->dispatch_live_cue(cues[(i / 20u) % cues.size()], *r.mixer);
        }
        r.engine->render_frames(*r.mixer, pcm.data(), 735u);
    }
    g_count_allocs.store(false);
    const std::size_t live_allocs = g_alloc_count.load();
    std::cout << "[INFO] live steady path allocs=" << live_allocs << " over 240 frames\n";
    CHECK(live_allocs == 0u);

    // Steady sync_match_audio (no state transitions) + render is also zero-alloc.
    g_alloc_count.store(0u);
    g_count_allocs.store(true);
    for (std::size_t i = 0u; i < 120u; ++i) {
        (void)r.sync();
        r.engine->render_frames(*r.mixer, pcm.data(), 735u);
    }
    g_count_allocs.store(false);
    const std::size_t host_allocs = g_alloc_count.load();
    std::cout << "[INFO] host sync_match_audio+render steady allocs=" << host_allocs << " over 120 frames\n";
    CHECK(host_allocs == 0u);
    CHECK(any_nonzero(pcm));
}

// ---------------------------------------------------------------------------
// 6. int32 sums clamp into [-32767, 32767].
// ---------------------------------------------------------------------------
void test_clamped_mix() {
    ++g_groups;
    Rig r;
    r.mixer->set_master_volume(1.0f);
    r.mixer->set_bgm_volume(1.0f);
    r.mixer->set_sfx_volume(1.0f);
    (void)r.sync(true, true);
    for (int burst = 0; burst < 4; ++burst) {
        for (std::size_t bit = 1u; bit < kClassicHostAudioEventCount; ++bit) {
            r.engine->dispatch_live_cue(static_cast<ClassicHostAudioEventKind>(bit), *r.mixer);
        }
        r.engine->play_sfx(ClassicChiptuneSfx::kick_thump, *r.mixer, 0.0f, 2.0f);
        r.engine->play_sfx(ClassicChiptuneSfx::post_clang, *r.mixer, -1.0f, 2.0f);
        r.engine->play_sfx(ClassicChiptuneSfx::crowd_roar_swell, *r.mixer, 1.0f, 2.0f);
        r.engine->play_sfx(ClassicChiptuneSfx::trophy_fanfare, *r.mixer, 0.0f, 2.0f);
        const auto pcm = r.render(8192u);
        CHECK(any_nonzero(pcm));
        CHECK(within_limit(pcm));
    }
    // Direct clamp contract used by the mixer.
    CHECK(clamp_chiptune_pcm_i16(40000) == 32767);
    CHECK(clamp_chiptune_pcm_i16(-40000) == -32767);
    CHECK(clamp_chiptune_pcm_i16(-32768) == -32767);
    CHECK(clamp_chiptune_pcm_i16(1234) == 1234);
}

// ---------------------------------------------------------------------------
// 7. Replay Theater slow_mo / pause_scrub and host pause.
// ---------------------------------------------------------------------------
void test_replay_scrub_and_pause() {
    ++g_groups;
    Rig r;
    (void)r.sync();
    CHECK(r.engine->live_chiptune_status().tempo_scale_q12 == kClassicChiptuneUnityQ12);

    r.engine->set_live_scrub_mode(ClassicReplayScrubMode::slow_mo);
    ++r.state->last_sequence;
    (void)r.sync();
    auto st = r.engine->live_chiptune_status();
    CHECK(st.scrub_mode == ClassicReplayScrubMode::slow_mo);
    CHECK(st.tempo_scale_q12 == static_cast<std::uint16_t>(kClassicChiptuneUnityQ12 / 2u));

    // pause_scrub: BGM fades to silence (SFX/crowd slider 0 isolates BGM).
    r.mixer->set_sfx_volume(0.0f);
    r.engine->set_live_scrub_mode(ClassicReplayScrubMode::pause_scrub);
    ++r.state->last_sequence;
    (void)r.sync();
    st = r.engine->live_chiptune_status();
    CHECK(st.paused && st.scrub_mode == ClassicReplayScrubMode::pause_scrub);
    (void)r.render(4410u); // > 60 ms pause fade
    CHECK(all_zero(r.render(2048u)));

    r.engine->set_live_scrub_mode(ClassicReplayScrubMode::normal);
    ++r.state->last_sequence;
    (void)r.sync();
    st = r.engine->live_chiptune_status();
    CHECK(!st.paused && st.tempo_scale_q12 == kClassicChiptuneUnityQ12);
    CHECK(any_nonzero(r.render(2048u)));

    r.engine->set_live_paused(true);
    ++r.state->last_sequence;
    (void)r.sync();
    CHECK(r.engine->live_chiptune_status().paused);
    (void)r.render(4410u);
    CHECK(all_zero(r.render(2048u)));
    r.engine->set_live_paused(false);
    (void)r.sync();
    CHECK(any_nonzero(r.render(2048u)));

    // Late-clock urgency engages the tempo ramp.
    r.state->session.current.clock.remaining = 10u;
    ++r.state->last_sequence;
    (void)r.sync();
    st = r.engine->live_chiptune_status();
    CHECK(st.urgency_active);
    (void)r.render(44100u);
    CHECK(r.engine->live_chiptune_status().tempo_scale_q12 > kClassicChiptuneUnityQ12);
}

// ---------------------------------------------------------------------------
// 8. Legacy duck mirroring and 5-channel gain mapping from mixer sliders.
// ---------------------------------------------------------------------------
void test_duck_mirror_and_gains() {
    ++g_groups;
    Rig r;
    (void)r.sync();
    CHECK(r.engine->current_bgm_duck_pct() == 100);
    r.engine->trigger_bgm_duck(45u, 2662, 8u);
    CHECK(r.engine->current_bgm_duck_q12() == 2662); // legacy contract unchanged
    CHECK(r.engine->live_chiptune_status().effective_duck_q12 < kClassicChiptuneUnityQ12);
    (void)r.render(44100u * 2u);
    CHECK(r.engine->current_bgm_duck_q12() == 4096);
    CHECK(r.engine->live_chiptune_status().effective_duck_q12 == kClassicChiptuneUnityQ12);

    r.mixer->set_master_volume(0.5f);
    r.mixer->set_bgm_volume(0.25f);
    r.mixer->set_sfx_volume(0.75f);
    (void)r.render(256u);
    const auto st = r.engine->live_chiptune_status();
    CHECK(st.master_gain_percent == 50u);
    CHECK(st.bgm_gain_percent == 25u);
    CHECK(st.sfx_gain_percent == 75u);
    CHECK(st.crowd_gain_percent == 75u);
    CHECK(st.stinger_gain_percent == 25u);

    char json[1024] = {};
    std::size_t written = 0u;
    CHECK(r.engine->live_chiptune().export_status_json(json, sizeof(json), &written));
    const std::string js(json, written);
    CHECK(js.find("\"bgm_source\":\"builtin_chiptune_sequencer\"") != std::string::npos);
    CHECK(js.find("\"master_gain_percent\":50") != std::string::npos);
}

// ---------------------------------------------------------------------------
// 9. captain.classic.chiptune_self_check.v1
// ---------------------------------------------------------------------------
void test_self_check_json() {
    ++g_groups;
    const auto rep = run_classic_chiptune_self_check(1024u);
    CHECK(rep.schema == "captain.classic.chiptune_self_check.v1");
    CHECK(rep.frames_per_scenario == 1024u);
    CHECK(rep.stage_theme_valid_count == 34u && rep.stage_mapping_ok);
    CHECK(rep.themes_rendered_nonzero == 12u);
    CHECK(rep.sfx_cues_nonzero == 16u);
    CHECK(rep.stingers_nonzero == 6u);
    CHECK(rep.events_with_output == 21u);
    CHECK(rep.ducking_ok);
    CHECK(rep.slow_mo_ok);
    CHECK(rep.pause_scrub_ok);
    CHECK(rep.custom_pack_mask_ok);
    CHECK(rep.custom_pack_fallback_ok);
    CHECK(rep.custom_pack_track_mask == classic_chiptune_theme_mask_bit(ClassicChiptuneTheme::sao_paulo_match));
    CHECK(rep.live_default_active_ok);
    CHECK(rep.no_audio_silence_ok);
    CHECK(rep.peak_limit_valid && rep.peak_pcm_abs <= 32767u);
    CHECK(rep.deterministic_pcm_match);
    CHECK(rep.all_checks_passed);

    const std::string j1 = format_classic_chiptune_self_check_json(rep);
    const std::string j2 = format_classic_chiptune_self_check_json(run_classic_chiptune_self_check(1024u));
    CHECK(j1 == j2);
    CHECK(j1.find("\"schema\":\"captain.classic.chiptune_self_check.v1\"") != std::string::npos);
    CHECK(j1.find("\"all_checks_passed\":true") != std::string::npos);
    CHECK(j1.find("\"no_audio_silence_ok\":true") != std::string::npos);
    CHECK(j1.find("\"pcm_digest\":\"") != std::string::npos);
    CHECK(format_classic_chiptune_self_check_json(run_classic_chiptune_self_check(2048u)) != j1);
    std::cout << "[INFO] " << j1 << "\n";
}

// ---------------------------------------------------------------------------
// 10. Copy / reset / disable semantics.
// ---------------------------------------------------------------------------
void test_copy_reset_disable() {
    ++g_groups;
    Rig r;
    (void)r.sync();
    (void)r.render(1000u);
    auto copy = std::make_unique<ClassicHostAudioEngine>(*r.engine);
    std::vector<std::int16_t> a(4096u, 0);
    std::vector<std::int16_t> b(4096u, 0);
    r.engine->render_frames(*r.mixer, a.data(), 2048u);
    copy->render_frames(*r.mixer, b.data(), 2048u);
    CHECK(a == b);
    CHECK(any_nonzero(a));

    r.engine->set_live_scrub_mode(ClassicReplayScrubMode::slow_mo);
    r.engine->reset();
    CHECK(r.engine->live_chiptune_enabled());
    CHECK(r.engine->live_chiptune_status().sync_tick_count == 0u);
    CHECK(r.engine->live_scrub_mode() == ClassicReplayScrubMode::normal);
    CHECK(!r.engine->live_chiptune_owns_bgm());

    r.engine->set_live_chiptune_enabled(false);
    ++r.state->last_sequence;
    (void)r.sync();
    CHECK(r.engine->live_chiptune_status().sync_tick_count == 0u);
    CHECK(!r.engine->live_chiptune_owns_bgm());
    CHECK(any_nonzero(r.render(2048u))); // legacy BGM audible
    r.engine->set_live_chiptune_enabled(true);
    ++r.state->last_sequence;
    (void)r.sync();
    CHECK(r.engine->live_chiptune_owns_bgm());
}

} // namespace

int main() {
    try {
        test_default_on_single_bgm_source();
        test_no_audio_and_mute_silence();
        test_custom_pack_override_mask();
        test_discrete_cue_routing();
        test_steady_path_zero_allocs();
        test_clamped_mix();
        test_replay_scrub_and_pause();
        test_duck_mirror_and_gains();
        test_self_check_json();
        test_copy_reset_disable();
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }
    std::cout << "[PASS] classic_host_audio_chiptune_tests: " << g_groups << " test groups, "
              << g_assertions << " assertions passed.\n";
    return 0;
}
