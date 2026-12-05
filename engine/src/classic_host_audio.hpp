#pragma once

#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/match_runtime.hpp"
#include "captain/pass_outcome.hpp"

#include <chrono>
#include <cstdint>
#include <optional>

namespace captain {

// Fixed-step accumulator aligned to authentic NTSC NES 60.0988 Hz NMI cadence
// (16.639263 ms/frame), emitting one Classic simulation logic step per 3 video
// frames (~20.03 Hz) while keeping audio mixing and input polling smooth at 60 Hz.
class ClassicNmiFrameAccumulator {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr Clock::duration frame_period = std::chrono::nanoseconds(16639263);

    struct StepCounts {
        unsigned nmi_frames = 0;
        unsigned logic_steps = 0;
    };

    void reset(Clock::time_point now) noexcept {
        last_ = now;
        accum_ = Clock::duration::zero();
        nmi_phase_ = 0u;
    }

    StepCounts advance(Clock::time_point now) noexcept {
        if (now <= last_) {
            return {};
        }
        auto delta = now - last_;
        last_ = now;
        if (delta > frame_period * 4) {
            delta = frame_period * 4;
        }
        accum_ += delta;
        StepCounts out{};
        while (accum_ >= frame_period && out.nmi_frames < 4u) {
            accum_ -= frame_period;
            ++out.nmi_frames;
            ++nmi_phase_;
            if (nmi_phase_ >= 3u) {
                nmi_phase_ = 0u;
                ++out.logic_steps;
            }
        }
        return out;
    }

private:
    Clock::time_point last_{};
    Clock::duration accum_{};
    unsigned nmi_phase_ = 0u;
};

// Routes Classic state transitions & pass outcomes to ClassicAudioMixer BGM/SFX cues.
class ClassicAudioEventRouter {
public:
    void reset() noexcept {
        last_phase_.reset();
        last_pass_sequence_.reset();
        last_home_goals_.reset();
        last_away_goals_.reset();
        was_shot_flight_ = false;
        was_special_choosing_ = false;
    }

    static void play_menu_cursor(ClassicAudioMixer& mixer) {
        mixer.play_sfx(ClassicAudioCue::menu_cursor, false);
    }

    static void play_menu_confirm(ClassicAudioMixer& mixer) {
        mixer.play_sfx(ClassicAudioCue::menu_confirm, false);
    }

    static void play_menu_cancel(ClassicAudioMixer& mixer) {
        mixer.play_sfx(ClassicAudioCue::menu_cancel, false);
    }

    static void play_test_chime(ClassicAudioMixer& mixer) {
        mixer.play_sfx(ClassicAudioCue::menu_confirm);
        mixer.play_sfx(ClassicAudioCue::referee_whistle_short, 0.0f, 0.7f);
    }

    enum class DuelBeatCueKind : std::uint8_t {
        none = 0,
        shot_windup = 1,
        ball_flight_streak = 2,
        defender_clash = 3,
        keeper_duel = 4,
        stunned_keeper = 5,
        shot_approach = 6,
        keeper_outlet = 7,
        goal_celebration = 8
    };

    static std::optional<ClassicAudioCue> select_duel_cutin_sfx(
        DuelBeatCueKind kind,
        bool is_special_move = false) noexcept {
        switch (kind) {
        case DuelBeatCueKind::shot_windup:
            return is_special_move ? ClassicAudioCue::special_shot_charge : ClassicAudioCue::ball_kick_shot;
        case DuelBeatCueKind::ball_flight_streak:
            return ClassicAudioCue::ball_kick_shot;
        case DuelBeatCueKind::defender_clash:
            return ClassicAudioCue::tackle_impact;
        case DuelBeatCueKind::keeper_duel:
            return ClassicAudioCue::special_shot_charge;
        case DuelBeatCueKind::stunned_keeper:
            return ClassicAudioCue::player_blow_away;
        case DuelBeatCueKind::shot_approach:
            return ClassicAudioCue::special_shot_roar;
        case DuelBeatCueKind::keeper_outlet:
            return ClassicAudioCue::keeper_catch;
        case DuelBeatCueKind::goal_celebration:
            return ClassicAudioCue::crowd_goal_cheer;
        case DuelBeatCueKind::none:
        default:
            return std::nullopt;
        }
    }

    static void play_duel_cutin_cue(DuelBeatCueKind kind,
                                    ClassicAudioMixer& mixer,
                                    bool is_special_move = false,
                                    float pan = 0.0f) {
        if (const auto cue = select_duel_cutin_sfx(kind, is_special_move)) {
            mixer.play_sfx(*cue, pan, 0.85f);
        }
    }

    static ClassicAudioCue select_bgm(const PhaseSessionState& session) noexcept {
        if (session.phase == FieldSessionPhase::match_result_pending) {
            const bool winning = !session.score || session.score->left_goals >= session.score->right_goals;
            return winning ? ClassicAudioCue::victory_result_bgm : ClassicAudioCue::defeat_result_bgm;
        }
        if (session.original_penalty.has_value()) {
            return ClassicAudioCue::penalty_shootout_bgm;
        }
        if (session.phase == FieldSessionPhase::restart_tactics ||
            session.phase == FieldSessionPhase::period_end ||
            (session.phase >= FieldSessionPhase::observed_period_display &&
             session.phase <= FieldSessionPhase::observed_interval_restart)) {
            return ClassicAudioCue::halftime_tactics_bgm;
        }
        if (session.special_move_context.has_value() ||
            session.phase == FieldSessionPhase::keeper_presentation_pending) {
            return ClassicAudioCue::special_duel_bgm;
        }
        return session.current.field.side == 0u
            ? ClassicAudioCue::home_possession_bgm
            : ClassicAudioCue::away_possession_bgm;
    }

    void observe(const MatchRuntimeState& state,
                 const std::optional<PassOutcome>& pass_outcome,
                 ClassicAudioMixer& mixer) {
        const auto bgm = select_bgm(state.session);
        if (mixer.current_bgm() != bgm) {
            mixer.play_bgm(bgm, 250u);
        }
        if (state.session.score) {
            const auto hg = state.session.score->left_goals;
            const auto ag = state.session.score->right_goals;
            if ((last_home_goals_ && hg > *last_home_goals_) ||
                (last_away_goals_ && ag > *last_away_goals_)) {
                mixer.play_sfx(ClassicAudioCue::crowd_goal_cheer);
            }
            last_home_goals_ = hg;
            last_away_goals_ = ag;
        }
        const bool in_shot_flight = state.session.shot_flight.has_value();
        if (in_shot_flight && !was_shot_flight_) {
            mixer.play_sfx(ClassicAudioCue::ball_kick_shot);
        }
        was_shot_flight_ = in_shot_flight;

        const bool in_special_choosing = state.session.special_move_context &&
            state.session.special_move_context->menu &&
            state.session.special_move_context->menu->stage == SpecialMoveMenuStage::choosing;
        if (in_special_choosing && !was_special_choosing_) {
            mixer.play_sfx(ClassicAudioCue::special_shot_charge);
        } else if (!in_special_choosing && was_special_choosing_ &&
                   state.session.special_move_context.has_value()) {
            mixer.play_sfx(ClassicAudioCue::special_shot_roar);
        }
        was_special_choosing_ = in_special_choosing;

        if (last_phase_ != state.session.phase) {
            last_phase_ = state.session.phase;
            if (state.session.phase == FieldSessionPhase::goal_celebration_pending) {
                mixer.play_sfx(ClassicAudioCue::crowd_goal_cheer);
            } else if (state.session.phase == FieldSessionPhase::period_end ||
                       state.session.phase == FieldSessionPhase::match_result_pending) {
                mixer.play_sfx(ClassicAudioCue::referee_whistle_long);
            } else if (state.session.phase == FieldSessionPhase::goal_kickoff_pending ||
                       state.session.phase == FieldSessionPhase::restart_action_poll) {
                mixer.play_sfx(ClassicAudioCue::referee_whistle_short);
            } else if (state.session.phase == FieldSessionPhase::keeper_possession) {
                mixer.play_sfx(ClassicAudioCue::keeper_catch);
            } else if (state.session.phase == FieldSessionPhase::keeper_punch_recovery) {
                mixer.play_sfx(ClassicAudioCue::keeper_punch);
            }
        }
        if (pass_outcome && last_pass_sequence_ != state.last_sequence) {
            last_pass_sequence_ = state.last_sequence;
            mixer.play_sfx(pass_outcome->kind == PassOutcomeKind::intercepted
                ? ClassicAudioCue::tackle_impact
                : ClassicAudioCue::ball_kick_pass);
        }
    }

private:
    std::optional<FieldSessionPhase> last_phase_{};
    std::optional<std::uint64_t> last_pass_sequence_{};
    std::optional<std::uint8_t> last_home_goals_{};
    std::optional<std::uint8_t> last_away_goals_{};
    bool was_shot_flight_ = false;
    bool was_special_choosing_ = false;
};

} // namespace captain
