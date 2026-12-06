#include "captain/classic_chiptune_host_bridge.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace captain {

namespace {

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

} // namespace

ClassicChiptuneHostBridge::ClassicChiptuneHostBridge(std::uint32_t sample_rate) noexcept
    : sequencer_(sample_rate) {
    sequencer_.set_yield_to_custom_pack(true);
}

void ClassicChiptuneHostBridge::reset() noexcept {
    sequencer_.reset();
    sequencer_.set_yield_to_custom_pack(true);
    has_synced_ = false;
    last_paused_ = false;
    last_urgency_active_ = false;
    last_flow_state_ = ClassicHostMatchFlowState::title;
    last_bgm_phase_ = ClassicBgmMatchPhase::title_screen;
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

void ClassicChiptuneHostBridge::set_master_gain_q12(std::uint16_t gain_q12) noexcept {
    sequencer_.set_master_gain_q12(gain_q12);
}

void ClassicChiptuneHostBridge::set_sfx_gain_q12(std::uint16_t gain_q12) noexcept {
    sequencer_.set_sfx_gain_q12(gain_q12);
}

void ClassicChiptuneHostBridge::set_crowd_gain_percent(std::uint8_t percent) noexcept {
    sequencer_.set_crowd_gain_percent(percent);
}

void ClassicChiptuneHostBridge::set_pause_fade_ms(std::uint32_t fade_ms) noexcept {
    pause_fade_ms_ = std::min<std::uint32_t>(fade_ms, 5000u);
}

ClassicHostAudioBridgeStatus ClassicChiptuneHostBridge::sync_simulation_state(
    const ClassicHostAudioFrameInput& input) noexcept {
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

    if (decision.tempo_scale_q12 != last_target_tempo_q12_) {
        if (decision.urgency_active && urgency_ramp_frames_ > 0u && has_synced_) {
            sequencer_.trigger_urgency_ramp(urgency_ramp_frames_, decision.tempo_scale_q12);
        } else {
            sequencer_.set_tempo_scale_q12(decision.tempo_scale_q12);
        }
        last_target_tempo_q12_ = decision.tempo_scale_q12;
    }
    last_urgency_active_ = decision.urgency_active;

    if (input.paused != last_paused_) {
        sequencer_.set_paused_with_fade(input.paused, pause_fade_ms_);
        last_paused_ = input.paused;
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
        sequencer_.trigger_stinger(ClassicChiptuneStinger::password_valid_chime);
        break;
    case ClassicHostAudioEventKind::whistle_kickoff:
        sequencer_.trigger_sfx(ClassicChiptuneSfxCue::whistle_short);
        if (auto_crowd_enabled_) {
            sequencer_.set_crowd_envelope(ClassicCrowdEnvelopeKind::kickoff_buzz, 2000u);
        }
        break;
    case ClassicHostAudioEventKind::whistle_halftime:
        sequencer_.trigger_stinger(ClassicChiptuneStinger::whistle_break);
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
        sequencer_.trigger_stinger(ClassicChiptuneStinger::goal_sting);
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
        sequencer_.trigger_stinger(ClassicChiptuneStinger::level_up_jingle);
        break;
    case ClassicHostAudioEventKind::stage_clear:
        sequencer_.trigger_stinger(ClassicChiptuneStinger::stage_clear_chime);
        break;
    case ClassicHostAudioEventKind::rival_intro:
        sequencer_.trigger_stinger(ClassicChiptuneStinger::rival_intro_sting);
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
    st.bgm_overridden_by_custom_pack = res.use_custom_pack;
    st.paused = sequencer_.is_paused();
    st.urgency_active = last_urgency_active_;
    st.urgency_ramping = sequencer_.is_tempo_ramping();
    st.tempo_scale_q12 = sequencer_.tempo_scale_q12();
    st.effective_duck_q12 = sequencer_.effective_duck_factor_q12();
    st.active_crowd = sequencer_.crowd_envelope();
    st.stinger_active = sequencer_.is_stinger_active();
    st.active_sfx_count = static_cast<std::uint8_t>(sequencer_.active_sfx_count());
    st.sync_tick_count = sync_tick_count_;
    return st;
}

} // namespace captain
