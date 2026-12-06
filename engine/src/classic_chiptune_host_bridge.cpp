#include "captain/classic_chiptune_host_bridge.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace captain {

namespace {

std::uint16_t percent_to_q12(std::uint8_t percent) noexcept {
    const std::uint8_t clamped = std::min<std::uint8_t>(percent, 100u);
    return static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(clamped) * static_cast<std::uint32_t>(kClassicChiptuneUnityQ12)) / 100u);
}

std::uint8_t q12_to_percent(std::uint16_t q12) noexcept {
    const std::uint16_t clamped = std::min<std::uint16_t>(q12, kClassicChiptuneUnityQ12);
    return static_cast<std::uint8_t>(
        (static_cast<std::uint32_t>(clamped) * 100u + (kClassicChiptuneUnityQ12 / 2u)) /
        static_cast<std::uint32_t>(kClassicChiptuneUnityQ12));
}

struct CueNameEntry {
    std::string_view cue_name;
    ClassicChiptuneTheme theme;
};

inline constexpr std::array<CueNameEntry, kClassicChiptuneThemeCount> kModCueNameTable = {{
    {"bgm_title",        ClassicChiptuneTheme::title_theme},
    {"bgm_password",     ClassicChiptuneTheme::password_menu},
    {"bgm_sao_paulo",    ClassicChiptuneTheme::sao_paulo_match},
    {"bgm_japan_youth",  ClassicChiptuneTheme::japan_youth_match},
    {"bgm_world_youth",  ClassicChiptuneTheme::world_youth_match},
    {"bgm_brazil_final", ClassicChiptuneTheme::brazil_final_match},
    {"bgm_rival_duel",   ClassicChiptuneTheme::rival_duel_tension},
    {"bgm_special_shot", ClassicChiptuneTheme::special_shot_climax},
    {"bgm_halftime",     ClassicChiptuneTheme::halftime_tactics},
    {"bgm_victory",      ClassicChiptuneTheme::victory_fanfare},
    {"bgm_defeat",       ClassicChiptuneTheme::defeat_reflect},
    {"bgm_penalty",      ClassicChiptuneTheme::penalty_shootout}
}};

std::string_view bgm_source_id(BgmPlaybackSource src) noexcept {
    switch (src) {
    case BgmPlaybackSource::custom_pack_wav: return "custom_pack_wav";
    case BgmPlaybackSource::custom_pack_ogg: return "custom_pack_ogg";
    case BgmPlaybackSource::builtin_chiptune_sequencer:
    default:
        return "builtin_chiptune_sequencer";
    }
}

ClassicBgmMatchPhase map_flow_to_bgm_phase(
    ClassicHostMatchFlowState flow,
    std::uint8_t period) noexcept {
    switch (flow) {
    case ClassicHostMatchFlowState::title:
        return ClassicBgmMatchPhase::title_screen;
    case ClassicHostMatchFlowState::password_menu:
        return ClassicBgmMatchPhase::password_menu;
    case ClassicHostMatchFlowState::rival_duel:
        return ClassicBgmMatchPhase::rival_duel;
    case ClassicHostMatchFlowState::special_shot_cinematic:
        return ClassicBgmMatchPhase::special_shot;
    case ClassicHostMatchFlowState::halftime_tactics:
        return ClassicBgmMatchPhase::halftime_tactics;
    case ClassicHostMatchFlowState::penalty_shootout:
        return ClassicBgmMatchPhase::penalty_shootout;
    case ClassicHostMatchFlowState::victory_result:
        return ClassicBgmMatchPhase::victory_result;
    case ClassicHostMatchFlowState::defeat_result:
        return ClassicBgmMatchPhase::defeat_result;
    case ClassicHostMatchFlowState::extra_time:
        return (period >= 5u)
            ? ClassicBgmMatchPhase::penalty_shootout
            : ClassicBgmMatchPhase::extra_time;
    case ClassicHostMatchFlowState::kickoff:
    case ClassicHostMatchFlowState::field_play:
    default:
        if (period >= 5u) {
            return ClassicBgmMatchPhase::penalty_shootout;
        }
        if (period >= 3u) {
            return ClassicBgmMatchPhase::extra_time;
        }
        return ClassicBgmMatchPhase::kickoff_or_field_play;
    }
}

class JsonMeasureWriter {
public:
    JsonMeasureWriter(char* buf, std::size_t cap) noexcept
        : buf_(buf), cap_(cap) {}

    void put_char(char c) noexcept {
        if (buf_ != nullptr && pos_ + 1u < cap_) {
            buf_[pos_] = c;
        }
        ++pos_;
    }

    void put_str(std::string_view sv) noexcept {
        for (char c : sv) {
            put_char(c);
        }
    }

    void put_u64(std::uint64_t val) noexcept {
        std::array<char, 24> digits{};
        std::size_t n = 0u;
        do {
            if (n >= digits.size()) {
                break;
            }
            digits[n++] = static_cast<char>('0' + (val % 10ULL));
            val /= 10ULL;
        } while (val > 0ULL);
        for (std::size_t i = n; i > 0u; --i) {
            const std::size_t idx = i - 1u;
            if (idx < digits.size()) {
                put_char(digits[idx]);
            }
        }
    }

    void put_bool(bool b) noexcept {
        put_str(b ? "true" : "false");
    }

    bool ok_and_terminate() noexcept {
        if (buf_ == nullptr || pos_ >= cap_) {
            return false;
        }
        buf_[pos_] = '\0';
        return true;
    }

    std::size_t length() const noexcept { return pos_; }

private:
    char* buf_ = nullptr;
    std::size_t cap_ = 0u;
    std::size_t pos_ = 0u;
};

void serialize_status_into(const ClassicHostAudioBridgeStatus& st, JsonMeasureWriter& w) noexcept {
    w.put_str("{\"active_bgm_theme\":\"");
    w.put_str(classic_chiptune_theme_id(st.active_bgm_theme));
    w.put_str("\",\"bgm_source\":\"");
    w.put_str(bgm_source_id(st.bgm_source));
    w.put_str("\",\"scrub_mode\":\"");
    w.put_str(classic_replay_scrub_mode_id(st.scrub_mode));
    w.put_str("\",\"bgm_overridden_by_custom_pack\":");
    w.put_bool(st.bgm_overridden_by_custom_pack);
    w.put_str(",\"paused\":");
    w.put_bool(st.paused);
    w.put_str(",\"urgency_active\":");
    w.put_bool(st.urgency_active);
    w.put_str(",\"urgency_ramping\":");
    w.put_bool(st.urgency_ramping);
    w.put_str(",\"tempo_scale_q12\":");
    w.put_u64(st.tempo_scale_q12);
    w.put_str(",\"effective_duck_q12\":");
    w.put_u64(st.effective_duck_q12);
    w.put_str(",\"master_gain_percent\":");
    w.put_u64(st.master_gain_percent);
    w.put_str(",\"bgm_gain_percent\":");
    w.put_u64(st.bgm_gain_percent);
    w.put_str(",\"sfx_gain_percent\":");
    w.put_u64(st.sfx_gain_percent);
    w.put_str(",\"crowd_gain_percent\":");
    w.put_u64(st.crowd_gain_percent);
    w.put_str(",\"stinger_gain_percent\":");
    w.put_u64(st.stinger_gain_percent);
    w.put_str(",\"active_crowd\":\"");
    w.put_str(classic_crowd_envelope_id(st.active_crowd));
    w.put_str("\",\"stinger_active\":");
    w.put_bool(st.stinger_active);
    w.put_str(",\"active_sfx_count\":");
    w.put_u64(st.active_sfx_count);
    w.put_str(",\"custom_pack_track_mask\":");
    w.put_u64(st.custom_pack_track_mask);
    w.put_str(",\"sync_tick_count\":");
    w.put_u64(st.sync_tick_count);
    w.put_char('}');
}

} // namespace

std::string_view classic_replay_scrub_mode_id(ClassicReplayScrubMode mode) noexcept {
    switch (mode) {
    case ClassicReplayScrubMode::slow_mo: return "slow_mo";
    case ClassicReplayScrubMode::pause_scrub: return "pause_scrub";
    case ClassicReplayScrubMode::normal:
    default:
        return "normal";
    }
}

std::optional<ClassicChiptuneTheme> parse_custom_pack_bgm_cue_name(std::string_view cue_name) noexcept {
    if (cue_name.empty()) {
        return std::nullopt;
    }
    for (const auto& entry : kModCueNameTable) {
        if (entry.cue_name == cue_name) {
            return entry.theme;
        }
    }
    return std::nullopt;
}

bool build_custom_pack_track_mask_from_cue_names(
    const char* const* cue_names,
    std::size_t count,
    std::uint32_t& mask_out) noexcept {
    if (count == 0u) {
        mask_out = 0u;
        return true;
    }
    if (cue_names == nullptr) {
        return false;
    }
    std::uint32_t staged = 0u;
    for (std::size_t i = 0u; i < count; ++i) {
        if (cue_names[i] == nullptr) {
            return false;
        }
        const auto parsed = parse_custom_pack_bgm_cue_name(std::string_view(cue_names[i]));
        if (!parsed.has_value()) {
            return false;
        }
        staged |= classic_chiptune_theme_mask_bit(*parsed);
    }
    mask_out = staged;
    return true;
}

bool build_custom_pack_track_mask_from_cue_names(
    const std::string_view* cue_names,
    std::size_t count,
    std::uint32_t& mask_out) noexcept {
    if (count == 0u) {
        mask_out = 0u;
        return true;
    }
    if (cue_names == nullptr) {
        return false;
    }
    std::uint32_t staged = 0u;
    for (std::size_t i = 0u; i < count; ++i) {
        const auto parsed = parse_custom_pack_bgm_cue_name(cue_names[i]);
        if (!parsed.has_value()) {
            return false;
        }
        staged |= classic_chiptune_theme_mask_bit(*parsed);
    }
    mask_out = staged;
    return true;
}

bool export_audio_bridge_status_json(
    const ClassicHostAudioBridgeStatus& status,
    char* out_buf,
    std::size_t out_capacity,
    std::size_t* out_written) noexcept {
    if (out_buf == nullptr || out_capacity == 0u) {
        return false;
    }
    // Two-pass dry measure first so insufficient capacity leaves out_buf byte-for-byte unchanged.
    JsonMeasureWriter measurer(nullptr, 0u);
    serialize_status_into(status, measurer);
    const std::size_t needed = measurer.length();
    if (needed >= out_capacity) {
        return false;
    }
    JsonMeasureWriter writer(out_buf, out_capacity);
    serialize_status_into(status, writer);
    if (!writer.ok_and_terminate()) {
        return false;
    }
    if (out_written != nullptr) {
        *out_written = writer.length();
    }
    return true;
}

std::string export_audio_bridge_status_json(const ClassicHostAudioBridgeStatus& status) {
    JsonMeasureWriter measurer(nullptr, 0u);
    serialize_status_into(status, measurer);
    std::string out(measurer.length() + 1u, '\0');
    std::size_t written = 0u;
    if (!export_audio_bridge_status_json(status, out.data(), out.size(), &written)) {
        return "{}";
    }
    out.resize(written);
    return out;
}

ClassicChiptuneHostBridge::ClassicChiptuneHostBridge(std::uint32_t sample_rate) noexcept
    : sequencer_(sample_rate) {
    sequencer_.set_yield_to_custom_pack(true);
}

void ClassicChiptuneHostBridge::reset() noexcept {
    sequencer_.reset();
    sequencer_.set_yield_to_custom_pack(true);
    has_synced_ = false;
    last_effective_paused_ = false;
    last_urgency_active_ = false;
    last_flow_state_ = ClassicHostMatchFlowState::title;
    last_bgm_phase_ = ClassicBgmMatchPhase::title_screen;
    scrub_mode_ = ClassicReplayScrubMode::normal;
    master_gain_percent_ = 100u;
    bgm_gain_percent_ = 100u;
    sfx_gain_percent_ = 100u;
    crowd_gain_percent_ = 100u;
    stinger_gain_percent_ = 100u;
    last_target_tempo_q12_ = kClassicChiptuneUnityQ12;
    sync_tick_count_ = 0u;
}

bool ClassicChiptuneHostBridge::set_sample_rate(std::uint32_t sample_rate) noexcept {
    return sequencer_.set_sample_rate(sample_rate);
}

void ClassicChiptuneHostBridge::set_custom_pack_override_metadata(
    const CustomPackBgmOverrideMetadata& metadata) noexcept {
    sequencer_.set_custom_pack_override_metadata(metadata);
    sequencer_.set_yield_to_custom_pack(true);
}

void ClassicChiptuneHostBridge::set_custom_pack_track_mask(
    std::uint32_t track_mask,
    bool pack_loaded,
    ClassicBgmSourceFormat format) noexcept {
    CustomPackBgmOverrideMetadata meta{};
    meta.pack_loaded = pack_loaded;
    meta.pack_enabled = true;
    meta.theme_has_override = (track_mask != 0u);
    meta.allow_custom_bgm_overrides = true;
    meta.override_format = format;
    meta.pack_priority = 100;
    meta.custom_pack_track_mask = track_mask & kClassicChiptuneAllThemesMask;
    sequencer_.set_custom_pack_override_metadata(meta);
    sequencer_.set_yield_to_custom_pack(true);
}

void ClassicChiptuneHostBridge::clear_custom_pack() noexcept {
    CustomPackBgmOverrideMetadata empty{};
    sequencer_.set_custom_pack_override_metadata(empty);
    sequencer_.set_yield_to_custom_pack(true);
}

BgmSourceResolution ClassicChiptuneHostBridge::current_bgm_source_resolution() const noexcept {
    return resolve_bgm_playback_source(
        sequencer_.current_theme(),
        sequencer_.custom_pack_override_metadata());
}

void ClassicChiptuneHostBridge::set_master_gain_percent(std::uint8_t percent) noexcept {
    master_gain_percent_ = std::min<std::uint8_t>(percent, 100u);
    sequencer_.set_master_gain_q12(percent_to_q12(master_gain_percent_));
}

void ClassicChiptuneHostBridge::set_bgm_gain_percent(std::uint8_t percent) noexcept {
    bgm_gain_percent_ = std::min<std::uint8_t>(percent, 100u);
    sequencer_.set_duck_factor_q12(percent_to_q12(bgm_gain_percent_));
}

void ClassicChiptuneHostBridge::set_sfx_gain_percent(std::uint8_t percent) noexcept {
    sfx_gain_percent_ = std::min<std::uint8_t>(percent, 100u);
    sequencer_.set_sfx_gain_q12(percent_to_q12(sfx_gain_percent_));
}

void ClassicChiptuneHostBridge::set_crowd_gain_percent(std::uint8_t percent) noexcept {
    crowd_gain_percent_ = std::min<std::uint8_t>(percent, 100u);
    sequencer_.set_crowd_gain_percent(crowd_gain_percent_);
}

void ClassicChiptuneHostBridge::set_stinger_gain_percent(std::uint8_t percent) noexcept {
    stinger_gain_percent_ = std::min<std::uint8_t>(percent, 100u);
}

void ClassicChiptuneHostBridge::set_channel_mix_percentages(
    std::uint8_t master_pct,
    std::uint8_t bgm_pct,
    std::uint8_t sfx_pct,
    std::uint8_t crowd_pct,
    std::uint8_t stinger_pct) noexcept {
    set_master_gain_percent(master_pct);
    set_bgm_gain_percent(bgm_pct);
    set_sfx_gain_percent(sfx_pct);
    set_crowd_gain_percent(crowd_pct);
    set_stinger_gain_percent(stinger_pct);
}

void ClassicChiptuneHostBridge::set_master_gain_q12(std::uint16_t gain_q12) noexcept {
    sequencer_.set_master_gain_q12(gain_q12);
    master_gain_percent_ = q12_to_percent(sequencer_.master_gain_q12());
}

void ClassicChiptuneHostBridge::set_sfx_gain_q12(std::uint16_t gain_q12) noexcept {
    sequencer_.set_sfx_gain_q12(gain_q12);
    sfx_gain_percent_ = q12_to_percent(sequencer_.sfx_gain_q12());
}

void ClassicChiptuneHostBridge::set_scrub_mode(ClassicReplayScrubMode mode) noexcept {
    scrub_mode_ = mode;
}

void ClassicChiptuneHostBridge::set_pause_fade_ms(std::uint32_t fade_ms) noexcept {
    pause_fade_ms_ = std::min<std::uint32_t>(fade_ms, 5000u);
}

ClassicHostAudioBridgeStatus ClassicChiptuneHostBridge::sync_simulation_state(
    const ClassicHostAudioFrameInput& input) noexcept {
    scrub_mode_ = input.scrub_mode;

    ClassicBgmDirectorContext ctx{};
    ctx.stage_number = input.stage_number;
    ctx.phase = map_flow_to_bgm_phase(input.flow_state, input.period);
    ctx.clock_seconds_remaining = input.clock_seconds_remaining;
    ctx.is_second_half_or_late = (input.period >= 2u);
    ctx.is_sudden_death = input.is_sudden_death;
    ctx.is_boss_or_rival_match = input.is_boss_or_rival_match;
    ctx.goal_diff = input.goal_diff;

    const ClassicBgmDirectorDecision decision = select_classic_bgm_theme_for_context(ctx);
    if (!has_synced_ || !sequencer_.is_playing()) {
        sequencer_.play_theme(decision.theme);
    } else if (sequencer_.current_theme() != decision.theme) {
        sequencer_.crossfade_to(decision.theme, decision.recommended_crossfade_ms);
    }

    std::uint16_t target_tempo_q12 = decision.tempo_scale_q12;
    if (scrub_mode_ == ClassicReplayScrubMode::slow_mo) {
        target_tempo_q12 = std::max<std::uint16_t>(
            2048u, static_cast<std::uint16_t>(decision.tempo_scale_q12 / 2u));
    }

    if (target_tempo_q12 != last_target_tempo_q12_) {
        if (scrub_mode_ == ClassicReplayScrubMode::normal &&
            decision.urgency_active && urgency_ramp_frames_ > 0u && has_synced_) {
            sequencer_.trigger_urgency_ramp(urgency_ramp_frames_, target_tempo_q12);
        } else {
            sequencer_.set_tempo_scale_q12(target_tempo_q12);
        }
        last_target_tempo_q12_ = target_tempo_q12;
    }
    last_urgency_active_ = decision.urgency_active;

    const bool effective_paused = input.paused || (scrub_mode_ == ClassicReplayScrubMode::pause_scrub);
    if (effective_paused != last_effective_paused_) {
        sequencer_.set_paused_with_fade(effective_paused, pause_fade_ms_);
        last_effective_paused_ = effective_paused;
    }

    if (auto_crowd_enabled_ &&
        (!has_synced_ || input.flow_state != last_flow_state_ || ctx.phase != last_bgm_phase_)) {
        if (ctx.phase == ClassicBgmMatchPhase::penalty_shootout) {
            sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::penalty_tension, 0u);
        } else if (input.flow_state == ClassicHostMatchFlowState::kickoff) {
            sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::kickoff_buzz, 2000u);
        } else {
            switch (ctx.phase) {
            case ClassicBgmMatchPhase::kickoff_or_field_play:
            case ClassicBgmMatchPhase::extra_time:
            case ClassicBgmMatchPhase::rival_duel:
            case ClassicBgmMatchPhase::special_shot:
                if (sequencer_.crowd_envelope() == ClassicCrowdEnvelopeKind::off) {
                    sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::idle_murmur, 0u);
                }
                break;
            case ClassicBgmMatchPhase::victory_result:
                sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::goal_swell, 3000u);
                break;
            case ClassicBgmMatchPhase::title_screen:
            case ClassicBgmMatchPhase::password_menu:
            case ClassicBgmMatchPhase::halftime_tactics:
            case ClassicBgmMatchPhase::defeat_result:
            case ClassicBgmMatchPhase::penalty_shootout:
            default:
                sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::off, 0u);
                break;
            }
        }
    }

    if (input.event_mask != 0u) {
        for (std::size_t bit = 1u; bit < kClassicHostAudioEventCount; ++bit) {
            const std::uint32_t mask = (1u << static_cast<std::uint32_t>(bit));
            if ((input.event_mask & mask) != 0u) {
                dispatch_event(static_cast<ClassicHostAudioEventKind>(bit));
            }
        }
    }

    last_flow_state_ = input.flow_state;
    last_bgm_phase_ = ctx.phase;
    has_synced_ = true;
    ++sync_tick_count_;
    return status();
}

void ClassicChiptuneHostBridge::dispatch_event(ClassicHostAudioEventKind event) noexcept {
    const std::uint16_t stinger_q12 = percent_to_q12(stinger_gain_percent_);
    switch (event) {
    case ClassicHostAudioEventKind::menu_cursor:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::cursor);
        break;
    case ClassicHostAudioEventKind::menu_confirm:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::confirm);
        break;
    case ClassicHostAudioEventKind::menu_cancel:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::cancel);
        break;
    case ClassicHostAudioEventKind::menu_error:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::menu_error);
        break;
    case ClassicHostAudioEventKind::password_valid:
        sequencer_.trigger_stinger(ClassicChiptuneStinger::password_valid_chime, stinger_q12);
        break;
    case ClassicHostAudioEventKind::whistle_kickoff:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::whistle_short);
        if (auto_crowd_enabled_) {
            sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::kickoff_buzz, 2000u);
        }
        break;
    case ClassicHostAudioEventKind::whistle_halftime:
        sequencer_.trigger_stinger(ClassicChiptuneStinger::whistle_break, stinger_q12);
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::whistle_long);
        break;
    case ClassicHostAudioEventKind::whistle_fulltime:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::whistle_long);
        break;
    case ClassicHostAudioEventKind::dribble_step:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::dribble);
        break;
    case ClassicHostAudioEventKind::pass_kick:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::pass);
        break;
    case ClassicHostAudioEventKind::tackle_clash:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::tackle_clash);
        break;
    case ClassicHostAudioEventKind::special_shot_charge:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::special_charge);
        if (auto_crowd_enabled_) {
            sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::near_shot_gasp, 1500u);
        }
        break;
    case ClassicHostAudioEventKind::special_shot_launch:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::shot_launch);
        break;
    case ClassicHostAudioEventKind::keeper_catch:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::keeper_catch);
        break;
    case ClassicHostAudioEventKind::keeper_dive:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::keeper_dive);
        break;
    case ClassicHostAudioEventKind::near_shot_miss:
        if (auto_crowd_enabled_) {
            sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::near_shot_gasp, 1400u);
        }
        break;
    case ClassicHostAudioEventKind::goal_scored:
        sequencer_.trigger_stinger(ClassicChiptuneStinger::goal_sting, stinger_q12);
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::goal_roar);
        if (auto_crowd_enabled_) {
            sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::goal_swell, 3500u);
        }
        break;
    case ClassicHostAudioEventKind::goal_post_clang:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::post_clang);
        if (auto_crowd_enabled_) {
            sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::near_shot_gasp, 1200u);
        }
        break;
    case ClassicHostAudioEventKind::level_up:
        sequencer_.trigger_stinger(ClassicChiptuneStinger::level_up_jingle, stinger_q12);
        break;
    case ClassicHostAudioEventKind::stage_clear:
        sequencer_.trigger_stinger(ClassicChiptuneStinger::stage_clear_chime, stinger_q12);
        break;
    case ClassicHostAudioEventKind::rival_intro:
        sequencer_.trigger_stinger(ClassicChiptuneStinger::rival_intro_sting, stinger_q12);
        break;
    case ClassicHostAudioEventKind::none:
    default:
        break;
    }
}

void ClassicChiptuneHostBridge::render_pcm_frames(
    std::int16_t* mono_pcm_out,
    std::size_t frame_count) noexcept {
    sequencer_.render_bgm_and_sfx_pcm_frames(mono_pcm_out, frame_count);
}

ClassicHostAudioBridgeStatus ClassicChiptuneHostBridge::status() const noexcept {
    const auto& meta = sequencer_.custom_pack_override_metadata();
    const auto res = resolve_bgm_playback_source(sequencer_.current_theme(), meta);

    ClassicHostAudioBridgeStatus st{};
    st.active_bgm_theme = sequencer_.current_theme();
    st.bgm_source = res.source;
    st.scrub_mode = scrub_mode_;
    st.bgm_overridden_by_custom_pack = res.use_custom_pack;
    st.paused = sequencer_.is_paused();
    st.urgency_active = last_urgency_active_;
    st.urgency_ramping = sequencer_.is_tempo_ramping();
    st.tempo_scale_q12 = sequencer_.tempo_scale_q12();
    st.effective_duck_q12 = sequencer_.effective_duck_factor_q12();
    st.master_gain_percent = master_gain_percent_;
    st.bgm_gain_percent = bgm_gain_percent_;
    st.sfx_gain_percent = sfx_gain_percent_;
    st.crowd_gain_percent = crowd_gain_percent_;
    st.stinger_gain_percent = stinger_gain_percent_;
    st.active_crowd = sequencer_.crowd_envelope();
    st.stinger_active = sequencer_.is_stinger_active();
    st.active_sfx_count = static_cast<std::uint8_t>(sequencer_.active_sfx_count());
    st.custom_pack_track_mask = meta.custom_pack_track_mask;
    st.sync_tick_count = sync_tick_count_;
    return st;
}

bool ClassicChiptuneHostBridge::export_status_json(
    char* out_buf,
    std::size_t out_capacity,
    std::size_t* out_written) const noexcept {
    return export_audio_bridge_status_json(status(), out_buf, out_capacity, out_written);
}

} // namespace captain
