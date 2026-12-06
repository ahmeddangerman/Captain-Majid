#include "captain/classic_story_flow_bridge.hpp"

#include <exception>
#include <utility>

namespace captain {

std::string_view to_string(StoryFlowPhase phase) noexcept {
    switch (phase) {
    case StoryFlowPhase::idle: return "idle";
    case StoryFlowPhase::milestone_intro: return "milestone_intro";
    case StoryFlowPhase::pre_match: return "pre_match";
    case StoryFlowPhase::in_play: return "in_play";
    case StoryFlowPhase::halftime: return "halftime";
    case StoryFlowPhase::rival_showdown: return "rival_showdown";
    case StoryFlowPhase::post_match: return "post_match";
    case StoryFlowPhase::completed: return "completed";
    }
    return "idle";
}

bool ClassicStoryFlowController::attach_custom_story_pack_json(
    std::string_view json_utf8,
    std::string* error_out) {
    if (json_utf8.empty()) {
        if (error_out) {
            *error_out = "Empty custom story pack JSON";
        }
        return false;
    }

    try {
        const CampaignStoryOverridePack parsed = parse_campaign_story_override_json(json_utf8);
        std::vector<CampaignStoryBeat> candidate_beats;
        const auto& catalog = classic_campaign_story_catalog();
        for (const auto& st : catalog) {
            for (const auto& beat : st.beats) {
                const CampaignStoryMatchContext ctx{
                    st.stage,
                    beat.kind,
                    beat.score_condition == StoryScoreCondition::leading ||
                            beat.score_condition == StoryScoreCondition::victory
                        ? std::uint8_t{3u}
                        : (beat.score_condition == StoryScoreCondition::narrow_win
                            ? std::uint8_t{2u}
                            : (beat.score_condition == StoryScoreCondition::tied
                                ? std::uint8_t{1u}
                                : std::uint8_t{0u})),
                    beat.score_condition == StoryScoreCondition::trailing ||
                            beat.score_condition == StoryScoreCondition::defeat_retry
                        ? std::uint8_t{2u}
                        : std::uint8_t{1u},
                    false
                };
                for (const auto& ov : parsed.overrides) {
                    const bool by_id = !ov.beat_id.empty() && ov.beat_id == beat.beat_id;
                    const bool by_stage =
                        ov.beat_id.empty() && ov.stage == st.stage &&
                        (!ov.kind || *ov.kind == beat.kind) &&
                        (!ov.score_condition || *ov.score_condition == beat.score_condition);
                    if (by_id || by_stage) {
                        candidate_beats.push_back(resolve_campaign_beat_with_override(ctx, &parsed));
                        break;
                    }
                }
            }
        }

        std::string next_pack_id = parsed.pack_id;
        overridden_beats_ = std::move(candidate_beats);
        custom_pack_id_ = std::move(next_pack_id);
        has_custom_pack_ = true;

        // Re-bind active beat pointer safely if a stage is already active.
        if (stage_ != nullptr && active_beat_ != nullptr) {
            StoryBeatKind active_kind = StoryBeatKind::pre_match;
            if (phase_ == StoryFlowPhase::halftime) {
                active_kind = StoryBeatKind::halftime;
            } else if (phase_ == StoryFlowPhase::rival_showdown) {
                active_kind = StoryBeatKind::rival_showdown;
            } else if (phase_ == StoryFlowPhase::post_match) {
                active_kind = StoryBeatKind::post_match;
            }
            active_beat_ = resolve_beat_ptr(active_kind, score_condition_);
        }
        if (error_out) {
            error_out->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error_out) {
            *error_out = ex.what();
        }
        return false;
    }
}

void ClassicStoryFlowController::clear_custom_story_pack() noexcept {
    has_custom_pack_ = false;
    custom_pack_id_.clear();
    overridden_beats_.clear();
    if (stage_ != nullptr && active_beat_ != nullptr) {
        StoryBeatKind active_kind = StoryBeatKind::pre_match;
        if (phase_ == StoryFlowPhase::halftime) {
            active_kind = StoryBeatKind::halftime;
        } else if (phase_ == StoryFlowPhase::rival_showdown) {
            active_kind = StoryBeatKind::rival_showdown;
        } else if (phase_ == StoryFlowPhase::post_match) {
            active_kind = StoryBeatKind::post_match;
        }
        active_beat_ = resolve_beat_ptr(active_kind, score_condition_);
    }
}

const CampaignStoryBeat* ClassicStoryFlowController::resolve_beat_ptr(
    StoryBeatKind kind,
    StoryScoreCondition cond) const noexcept {
    if (!stage_) {
        return nullptr;
    }
    const CampaignStoryBeat* base = find_campaign_story_beat(stage_->stage, kind, cond);
    if (!base) {
        return nullptr;
    }
    if (has_custom_pack_) {
        for (const auto& ov : overridden_beats_) {
            if (ov.beat_id == base->beat_id) {
                return &ov;
            }
        }
    }
    return base;
}

void ClassicStoryFlowController::enter_beat_phase(
    StoryFlowPhase next_phase,
    StoryBeatKind kind,
    StoryScoreCondition cond,
    bool show_special_cue) noexcept {
    active_beat_ = resolve_beat_ptr(kind, cond);
    phase_ = next_phase;
    score_condition_ = cond;
    special_cue_active_ = show_special_cue;
    skipped_ = false;
    dwell_total_ = active_beat_ ? active_beat_->dwell_frames : 0u;
    dwell_remaining_ = dwell_total_;
}

bool ClassicStoryFlowController::enter_pre_match_phase() noexcept {
    if (!stage_) {
        return false;
    }
    scene_player_.reset();
    enter_beat_phase(StoryFlowPhase::pre_match, StoryBeatKind::pre_match, StoryScoreCondition::any, false);
    return active_beat_ != nullptr;
}

bool ClassicStoryFlowController::begin_stage(std::uint8_t stage, bool play_milestone_intro) noexcept {
    const CampaignStageStory* next_stage = find_campaign_stage_story(stage);
    if (!next_stage) {
        return false;
    }
    stage_ = next_stage;
    active_beat_ = nullptr;
    scene_player_.reset();
    special_cue_active_ = false;
    skipped_ = false;
    score_condition_ = StoryScoreCondition::any;

    if (play_milestone_intro && scene_player_.start_scene(stage)) {
        phase_ = StoryFlowPhase::milestone_intro;
        dwell_total_ = scene_player_.current_page_dwell_frames();
        dwell_remaining_ = dwell_total_;
        return true;
    }
    return enter_pre_match_phase();
}

bool ClassicStoryFlowController::trigger_halftime(
    std::uint8_t home_goals,
    std::uint8_t away_goals) noexcept {
    if (!stage_) {
        return false;
    }
    scene_player_.reset();
    const StoryScoreCondition cond = resolve_story_score_condition(
        StoryBeatKind::halftime, home_goals, away_goals, false);
    enter_beat_phase(StoryFlowPhase::halftime, StoryBeatKind::halftime, cond, false);
    return active_beat_ != nullptr;
}

bool ClassicStoryFlowController::trigger_rival_showdown(bool include_special_cue) noexcept {
    if (!stage_) {
        return false;
    }
    scene_player_.reset();
    enter_beat_phase(
        StoryFlowPhase::rival_showdown,
        StoryBeatKind::rival_showdown,
        StoryScoreCondition::any,
        include_special_cue);
    return active_beat_ != nullptr;
}

bool ClassicStoryFlowController::trigger_post_match(
    std::uint8_t home_goals,
    std::uint8_t away_goals,
    bool home_won_shootout) noexcept {
    if (!stage_) {
        return false;
    }
    scene_player_.reset();
    const StoryScoreCondition cond = resolve_story_score_condition(
        StoryBeatKind::post_match, home_goals, away_goals, home_won_shootout);
    enter_beat_phase(StoryFlowPhase::post_match, StoryBeatKind::post_match, cond, false);
    return active_beat_ != nullptr;
}

bool ClassicStoryFlowController::advance() noexcept {
    if (!stage_) {
        return false;
    }
    switch (phase_) {
    case StoryFlowPhase::milestone_intro:
        if (scene_player_.advance_page()) {
            dwell_total_ = scene_player_.current_page_dwell_frames();
            dwell_remaining_ = dwell_total_;
            return true;
        }
        return enter_pre_match_phase();
    case StoryFlowPhase::pre_match:
    case StoryFlowPhase::halftime:
    case StoryFlowPhase::rival_showdown:
        active_beat_ = nullptr;
        special_cue_active_ = false;
        dwell_total_ = 0u;
        dwell_remaining_ = 0u;
        phase_ = StoryFlowPhase::in_play;
        return true;
    case StoryFlowPhase::post_match:
        active_beat_ = nullptr;
        special_cue_active_ = false;
        dwell_total_ = 0u;
        dwell_remaining_ = 0u;
        phase_ = StoryFlowPhase::completed;
        return true;
    case StoryFlowPhase::idle:
    case StoryFlowPhase::in_play:
    case StoryFlowPhase::completed:
    default:
        return false;
    }
}

bool ClassicStoryFlowController::tick_frame() noexcept {
    if (!auto_advance_enabled_) {
        return false;
    }
    if (phase_ != StoryFlowPhase::milestone_intro &&
        phase_ != StoryFlowPhase::pre_match &&
        phase_ != StoryFlowPhase::halftime &&
        phase_ != StoryFlowPhase::rival_showdown &&
        phase_ != StoryFlowPhase::post_match) {
        return false;
    }
    if (dwell_remaining_ > 1u) {
        --dwell_remaining_;
        return false;
    }
    dwell_remaining_ = 0u;
    return advance();
}

bool ClassicStoryFlowController::skip() noexcept {
    if (!stage_) {
        return false;
    }
    switch (phase_) {
    case StoryFlowPhase::milestone_intro:
        if (!scene_player_.skip_scene()) {
            return false;
        }
        if (!enter_pre_match_phase()) {
            return false;
        }
        skipped_ = true;
        return true;
    case StoryFlowPhase::pre_match:
    case StoryFlowPhase::halftime:
    case StoryFlowPhase::rival_showdown:
        active_beat_ = nullptr;
        special_cue_active_ = false;
        dwell_total_ = 0u;
        dwell_remaining_ = 0u;
        phase_ = StoryFlowPhase::in_play;
        skipped_ = true;
        return true;
    case StoryFlowPhase::post_match:
        active_beat_ = nullptr;
        special_cue_active_ = false;
        dwell_total_ = 0u;
        dwell_remaining_ = 0u;
        phase_ = StoryFlowPhase::completed;
        skipped_ = true;
        return true;
    case StoryFlowPhase::idle:
    case StoryFlowPhase::in_play:
    case StoryFlowPhase::completed:
    default:
        return false;
    }
}

void ClassicStoryFlowController::reset() noexcept {
    stage_ = nullptr;
    active_beat_ = nullptr;
    scene_player_.reset();
    phase_ = StoryFlowPhase::idle;
    score_condition_ = StoryScoreCondition::any;
    dwell_total_ = 0u;
    dwell_remaining_ = 0u;
    special_cue_active_ = false;
    skipped_ = false;
}

ClassicStoryFlowView ClassicStoryFlowController::current_view() const noexcept {
    ClassicStoryFlowView out{};
    out.language = language_;
    out.right_to_left = is_story_language_rtl(language_);
    out.auto_advance_enabled = auto_advance_enabled_;
    out.phase = phase_;
    out.score_condition = score_condition_;
    out.skipped = skipped_;
    out.dwell_frames_total = dwell_total_;
    out.dwell_frames_remaining = dwell_remaining_;

    if (!stage_) {
        return out;
    }

    out.stage = stage_->stage;
    out.opponent_team_id = stage_->opponent_team_id;
    out.arc = stage_->arc;
    out.stage_title = localized_story_text(stage_->stage_title, language_);
    out.opponent_name = localized_story_text(stage_->opponent_name, language_);

    if (phase_ == StoryFlowPhase::milestone_intro) {
        const auto* page = scene_player_.current_page();
        const auto* scene = scene_player_.current_scene();
        if (page && scene) {
            out.active = true;
            out.skippable = scene->skippable;
            out.has_milestone_pages = true;
            out.page_index = scene_player_.current_page_index();
            out.page_count = scene_player_.page_count();
            out.scene_or_beat_id = scene->scene_id;
            out.speaker_id = page->speaker_id;
            out.speaker_name = localized_story_text(page->speaker_name, language_);
            out.portrait_expression = page->portrait_expression;
            out.dialogue_text = localized_story_text(page->text, language_);
            out.bgm_theme = page->bgm_theme;
            out.sfx_cue = page->sfx_cue;
        }
        return out;
    }

    if (active_beat_ != nullptr &&
        (phase_ == StoryFlowPhase::pre_match ||
         phase_ == StoryFlowPhase::halftime ||
         phase_ == StoryFlowPhase::rival_showdown ||
         phase_ == StoryFlowPhase::post_match)) {
        out.active = true;
        out.skippable = true;
        out.page_index = 0u;
        out.page_count = 1u;
        out.scene_or_beat_id = active_beat_->beat_id;
        out.speaker_id = active_beat_->speaker_id;
        out.speaker_name = localized_story_text(active_beat_->speaker_name, language_);
        out.portrait_expression = active_beat_->portrait_expression;
        out.dialogue_text = localized_story_text(active_beat_->text, language_);
        out.bgm_theme = active_beat_->bgm_theme;
        out.sfx_cue = active_beat_->sfx_cue;

        if (phase_ == StoryFlowPhase::halftime) {
            out.has_tactical_hint = true;
            out.tactical_hint = localized_story_text(stage_->halftime_tactical_hint, language_);
        } else if (phase_ == StoryFlowPhase::rival_showdown && special_cue_active_) {
            out.has_special_cue = true;
            out.special_cue_id = stage_->rival_special_cue.cue_id;
            out.special_cue_move_key = stage_->rival_special_cue.trigger_move_key;
            out.special_cue_caption = localized_story_text(stage_->rival_special_cue.caption, language_);
        } else if (phase_ == StoryFlowPhase::post_match) {
            out.has_next_stage_teaser = true;
            out.next_stage_teaser = localized_story_text(stage_->next_stage_teaser, language_);
        }
    }
    return out;
}

} // namespace captain
