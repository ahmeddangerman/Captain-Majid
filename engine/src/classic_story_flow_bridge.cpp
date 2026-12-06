#include "captain/classic_story_flow_bridge.hpp"

#include <array>
#include <cstddef>
#include <cstring>
#include <exception>
#include <utility>

namespace captain {
namespace {

constexpr std::uint32_t kSnapshotMagic = 0x46534D43u; // 'CMSF'
constexpr std::uint16_t kSnapshotVersion = 1u;
constexpr std::uint16_t kFlagAutoAdvance = 1u << 0u;
constexpr std::uint16_t kFlagSpecialCueActive = 1u << 1u;
constexpr std::uint16_t kFlagSkipped = 1u << 2u;
constexpr std::uint16_t kFlagHasCustomPack = 1u << 3u;
constexpr std::uint16_t kAllKnownFlags =
    kFlagAutoAdvance | kFlagSpecialCueActive | kFlagSkipped | kFlagHasCustomPack;

constexpr std::uint64_t fnv1a_step(std::uint64_t h, unsigned char byte) noexcept {
    return (h ^ static_cast<std::uint64_t>(byte)) * 1099511628211ULL;
}

std::uint64_t fnv1a_bytes(const void* data, std::size_t size, std::uint64_t seed = 14695981039346656037ULL) noexcept {
    const auto* ptr = static_cast<const unsigned char*>(data);
    std::uint64_t h = seed;
    for (std::size_t i = 0u; i < size; ++i) {
        h = fnv1a_step(h, ptr[i]);
    }
    return h;
}

std::uint64_t fnv1a_sv(std::string_view sv, std::uint64_t seed) noexcept {
    return fnv1a_bytes(sv.data(), sv.size(), seed);
}

std::uint64_t compute_snapshot_checksum(const ClassicStoryFlowSnapshot& snap) noexcept {
    return fnv1a_bytes(&snap, offsetof(ClassicStoryFlowSnapshot, checksum_fnv1a));
}

struct ArcEndingPageSeed {
    const char* speaker_id;
    const char* speaker_en;
    const char* speaker_ar;
    const char* speaker_ja;
    StoryPortraitExpression expression;
    const char* bgm_theme;
    const char* sfx_cue;
    std::uint16_t dwell_frames;
    const char* text_en;
    const char* text_ar;
    const char* text_ja;
};

struct ArcEndingSeed {
    std::uint8_t stage;
    const char* scene_id;
    std::size_t page_count;
    std::array<ArcEndingPageSeed, 4> pages;
};

constexpr std::array<ArcEndingSeed, 3> kArcEndings{{
    {
        6u,
        "arc_ending_stage_06_rio_cup",
        3u,
        {{
            {
                "tsubasa",
                "Tsubasa Ozora", "تسوباسا أوزورا", "大空翼",
                StoryPortraitExpression::smiling,
                "victory_fanfare", "trophy_fanfare", 210u,
                "The Rio Cup trophy shines over Maracanã! São Paulo stands at the top of Brazil!",
                "تتألق كأس ريو فوق ملعب ماراكانا! ساو باولو يتربع على قمة البرازيل!",
                "マラカナンにリオカップのトロフィーが輝く！サンパウロがブラジルの頂点に立った！"
            },
            {
                "santana",
                "Carlos Santana", "كارلوس سانتانا", "カルロス・サンターナ",
                StoryPortraitExpression::neutral,
                "victory_fanfare", "confirm", 210u,
                "You proved heart beats cold numbers, Ozora. Next time we meet in the World Cup!",
                "أثبتَّ أن القلب يهزم الأرقام الباردة يا أوزورا. موعدنا القادم في كأس العالم!",
                "計算を超えたお前の情熱の勝ちだ、大空。次は世界の舞台で会おう！"
            },
            {
                "roberto",
                "Roberto Hongo", "روبرتو هونغو", "ロベルト本郷",
                StoryPortraitExpression::smiling,
                "victory_fanfare", "whistle_long", 220u,
                "Meanwhile in Japan, Misaki and the High School rivals begin their own battle!",
                "في هذه الأثناء في اليابان، يبدأ ميساكي ومنافسو المدارس معركتهم الكبرى!",
                "その頃日本では、岬や全国のライバルたちの熱い戦いが始まろうとしていた！"
            },
            {"tsubasa", "", "", "", StoryPortraitExpression::neutral, "victory_fanfare", "confirm", 180u, "", "", ""}
        }}
    },
    {
        15u,
        "arc_ending_stage_15_japan_crown",
        3u,
        {{
            {
                "wakabayashi",
                "Genzo Wakabayashi", "غينزو واكاباياشي", "若林源三",
                StoryPortraitExpression::smiling,
                "victory_fanfare", "confirm", 210u,
                "That duel settled it, Tsubasa. Europe and Japan are ready to fuse into one team!",
                "لقد حسمت هذه المواجهة الأمر يا تسوباسا. حان وقت توحيد منتخب اليابان!",
                "この勝負で確信したぜ、翼。俺たち日本代表が一つになる時が来たな！"
            },
            {
                "misaki",
                "Taro Misaki", "تارو ميساكي", "岬太郎",
                StoryPortraitExpression::smiling,
                "victory_fanfare", "confirm", 210u,
                "Welcome back, Tsubasa! Everyone from Nankatsu, Toho, Furano, and Musashi awaits!",
                "أهلاً بعودتك يا تسوباسا! نجوم نانكاتسو وتوهو وفورانو وموساشي بانتظارك!",
                "おかえり、翼くん！南葛も東邦もふらのも武蔵も、みんな待っているよ！"
            },
            {
                "tsubasa",
                "Tsubasa Ozora", "تسوباسا أوزورا", "大空翼",
                StoryPortraitExpression::determined,
                "world_youth_match", "whistle_short", 220u,
                "Next stop: the World Youth Championship! Together, Japan takes on the world!",
                "المحطة التالية: بطولة شباب العالم! معاً سنواجه أقوى منتخبات الكوكب!",
                "次はいよいよワールドユースだ！全日本ユースで世界の頂点へ挑もう！"
            },
            {"tsubasa", "", "", "", StoryPortraitExpression::neutral, "victory_fanfare", "confirm", 180u, "", "", ""}
        }}
    },
    {
        34u,
        "arc_ending_stage_34_world_finale",
        4u,
        {{
            {
                "tsubasa",
                "Tsubasa Ozora", "تسوباسا أوزورا", "大空翼",
                StoryPortraitExpression::smiling,
                "victory_fanfare", "trophy_fanfare", 240u,
                "The final whistle echoes across São Paulo—Japan are the World Youth Champions!!",
                "صافرة النهاية تدوي في ساو باولو — اليابان بطلة كأس العالم للشباب!!",
                "サンパウロに優勝のホイッスルが響き渡る――全日本ユース、世界制覇だ！！"
            },
            {
                "hyuga",
                "Kojiro Hyuga", "كوجيرو هيوغا", "日向小次郎",
                StoryPortraitExpression::smiling,
                "victory_fanfare", "goal_roar", 210u,
                "Even Coimbra and Brazil couldn't stop Japan's Golden Generation! We did it!",
                "حتى كوامبرا والبرازيل لم يوقفا جيل اليابان الذهبي! لقد حققنا الحلم!",
                "コインブラのブラジルすら打ち破ったんだ！俺たちの勝利だぜ、翼！"
            },
            {
                "wakabayashi",
                "Genzo Wakabayashi", "غينزو واكاباياشي", "若林源三",
                StoryPortraitExpression::determined,
                "victory_fanfare", "confirm", 210u,
                "Every single rival pushed us here across all 34 stages—remember this night forever!",
                "كل منافس واجهناه عبر المراحل الـ\u206634\u2069 صنع هذا المجد — ليلة لا تُنسى!",
                "全34戦、すべての強敵との戦いがこの栄冠に繋がったんだ！"
            },
            {
                "roberto",
                "Roberto Hongo", "روبرتو هونغو", "ロベルト本郷",
                StoryPortraitExpression::smiling,
                "victory_fanfare", "trophy_fanfare", 240u,
                "You conquered the world, Tsubasa. Keep chasing the ball with that smile forever!",
                "لقد تربعت على عرش العالم يا تسوباسا. واصل الركض خلف الكرة بتلك الابتسامة!",
                "よくやったな、翼。これからもその笑顔で世界中のピッチを駆け抜けろ！"
            }
        }}
    }
}};

const ArcEndingSeed* find_arc_ending_seed(std::uint8_t stage) noexcept {
    for (const auto& entry : kArcEndings) {
        if (entry.stage == stage) {
            return &entry;
        }
    }
    return nullptr;
}

} // namespace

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
    case StoryFlowPhase::arc_ending: return "arc_ending";
    }
    return "idle";
}

bool has_campaign_arc_ending(std::uint8_t stage) noexcept {
    return find_arc_ending_seed(stage) != nullptr;
}

std::size_t campaign_arc_ending_page_count(std::uint8_t stage) noexcept {
    const auto* seed = find_arc_ending_seed(stage);
    return seed ? seed->page_count : 0u;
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

std::uint64_t ClassicStoryFlowController::compute_custom_pack_hash() const noexcept {
    if (!has_custom_pack_) {
        return 0u;
    }
    std::uint64_t h = 14695981039346656037ULL;
    h = fnv1a_sv(custom_pack_id_, h);
    h = fnv1a_step(h, 0xFFu);
    for (const auto& beat : overridden_beats_) {
        h = fnv1a_sv(beat.beat_id, h);
        h = fnv1a_step(h, static_cast<unsigned char>(beat.portrait_expression));
        h = fnv1a_sv(beat.text.en, h);
        h = fnv1a_sv(beat.text.ar, h);
        h = fnv1a_sv(beat.text.ja, h);
    }
    return h == 0u ? 1u : h;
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
    arc_ending_page_index_ = 0u;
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

bool ClassicStoryFlowController::enter_arc_ending_phase() noexcept {
    if (!stage_) {
        return false;
    }
    const auto* ending = find_arc_ending_seed(stage_->stage);
    if (!ending || ending->page_count == 0u) {
        return false;
    }
    active_beat_ = nullptr;
    scene_player_.reset();
    special_cue_active_ = false;
    arc_ending_page_index_ = 0u;
    phase_ = StoryFlowPhase::arc_ending;
    dwell_total_ = ending->pages[0].dwell_frames;
    dwell_remaining_ = dwell_total_;
    return true;
}

bool ClassicStoryFlowController::begin_stage(std::uint8_t stage, bool play_milestone_intro) noexcept {
    const CampaignStageStory* next_stage = find_campaign_stage_story(stage);
    if (!next_stage) {
        return false;
    }
    stage_ = next_stage;
    active_beat_ = nullptr;
    scene_player_.reset();
    arc_ending_page_index_ = 0u;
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
    case StoryFlowPhase::post_match: {
        const bool won_stage =
            score_condition_ == StoryScoreCondition::victory ||
            score_condition_ == StoryScoreCondition::narrow_win;
        if (won_stage && enter_arc_ending_phase()) {
            return true;
        }
        active_beat_ = nullptr;
        special_cue_active_ = false;
        dwell_total_ = 0u;
        dwell_remaining_ = 0u;
        phase_ = StoryFlowPhase::completed;
        return true;
    }
    case StoryFlowPhase::arc_ending: {
        const auto* ending = find_arc_ending_seed(stage_->stage);
        if (ending && arc_ending_page_index_ + 1u < ending->page_count) {
            ++arc_ending_page_index_;
            dwell_total_ = ending->pages[arc_ending_page_index_].dwell_frames;
            dwell_remaining_ = dwell_total_;
            return true;
        }
        arc_ending_page_index_ = 0u;
        dwell_total_ = 0u;
        dwell_remaining_ = 0u;
        phase_ = StoryFlowPhase::completed;
        return true;
    }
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
        phase_ != StoryFlowPhase::post_match &&
        phase_ != StoryFlowPhase::arc_ending) {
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
    case StoryFlowPhase::post_match: {
        const bool won_stage =
            score_condition_ == StoryScoreCondition::victory ||
            score_condition_ == StoryScoreCondition::narrow_win;
        if (won_stage && enter_arc_ending_phase()) {
            skipped_ = true;
            return true;
        }
        active_beat_ = nullptr;
        special_cue_active_ = false;
        dwell_total_ = 0u;
        dwell_remaining_ = 0u;
        phase_ = StoryFlowPhase::completed;
        skipped_ = true;
        return true;
    }
    case StoryFlowPhase::arc_ending:
        arc_ending_page_index_ = 0u;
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
    arc_ending_page_index_ = 0u;
    phase_ = StoryFlowPhase::idle;
    score_condition_ = StoryScoreCondition::any;
    dwell_total_ = 0u;
    dwell_remaining_ = 0u;
    special_cue_active_ = false;
    skipped_ = false;
}

ClassicStoryFlowSnapshot ClassicStoryFlowController::export_snapshot() const noexcept {
    ClassicStoryFlowSnapshot snap;
    std::memset(&snap, 0, sizeof(snap));
    snap.magic = kSnapshotMagic;
    snap.version = kSnapshotVersion;

    std::uint16_t fl = 0u;
    if (auto_advance_enabled_) fl |= kFlagAutoAdvance;
    if (special_cue_active_) fl |= kFlagSpecialCueActive;
    if (skipped_) fl |= kFlagSkipped;
    if (has_custom_pack_) fl |= kFlagHasCustomPack;
    snap.flags = fl;

    snap.stage = stage_ ? stage_->stage : 0u;
    snap.phase = static_cast<std::uint8_t>(phase_);
    snap.score_condition = static_cast<std::uint8_t>(score_condition_);
    snap.language = static_cast<std::uint8_t>(language_);

    if (phase_ == StoryFlowPhase::milestone_intro) {
        snap.page_index = static_cast<std::uint16_t>(scene_player_.current_page_index());
    } else if (phase_ == StoryFlowPhase::arc_ending) {
        snap.page_index = static_cast<std::uint16_t>(arc_ending_page_index_);
    } else {
        snap.page_index = 0u;
    }

    snap.dwell_total = dwell_total_;
    snap.dwell_remaining = dwell_remaining_;
    snap.reserved = 0u;
    snap.custom_pack_hash = compute_custom_pack_hash();
    snap.checksum_fnv1a = compute_snapshot_checksum(snap);
    return snap;
}

bool ClassicStoryFlowController::restore_snapshot(const ClassicStoryFlowSnapshot& snap) noexcept {
    if (snap.magic != kSnapshotMagic || snap.version != kSnapshotVersion) {
        return false;
    }
    if (snap.reserved != 0u || (snap.flags & ~kAllKnownFlags) != 0u) {
        return false;
    }
    if (snap.checksum_fnv1a != compute_snapshot_checksum(snap)) {
        return false;
    }
    if (snap.language > static_cast<std::uint8_t>(ClassicLanguage::japanese)) {
        return false;
    }
    if (snap.phase > static_cast<std::uint8_t>(StoryFlowPhase::arc_ending)) {
        return false;
    }
    if (snap.score_condition > static_cast<std::uint8_t>(StoryScoreCondition::defeat_retry)) {
        return false;
    }
    if (snap.dwell_remaining > snap.dwell_total) {
        return false;
    }

    const bool snap_has_custom = (snap.flags & kFlagHasCustomPack) != 0u;
    if (snap_has_custom) {
        if (!has_custom_pack_ || snap.custom_pack_hash != compute_custom_pack_hash()) {
            return false;
        }
    } else if (snap.custom_pack_hash != 0u) {
        return false;
    }

    const auto next_phase = static_cast<StoryFlowPhase>(snap.phase);
    const auto next_cond = static_cast<StoryScoreCondition>(snap.score_condition);
    const auto next_lang = static_cast<ClassicLanguage>(snap.language);
    const bool next_auto = (snap.flags & kFlagAutoAdvance) != 0u;
    const bool next_cue = (snap.flags & kFlagSpecialCueActive) != 0u;
    const bool next_skipped = (snap.flags & kFlagSkipped) != 0u;

    if (snap.stage == 0u) {
        if (next_phase != StoryFlowPhase::idle || snap.page_index != 0u ||
            snap.dwell_total != 0u || snap.dwell_remaining != 0u || next_cue || next_skipped) {
            return false;
        }
        if (!snap_has_custom && has_custom_pack_) {
            has_custom_pack_ = false;
            custom_pack_id_.clear();
            overridden_beats_.clear();
        }
        reset();
        language_ = next_lang;
        auto_advance_enabled_ = next_auto;
        return true;
    }

    const CampaignStageStory* next_stage = find_campaign_stage_story(snap.stage);
    if (!next_stage) {
        return false;
    }

    const CampaignStoryBeat* next_beat = nullptr;
    switch (next_phase) {
    case StoryFlowPhase::milestone_intro: {
        const auto* ms = find_campaign_milestone_scene(snap.stage);
        if (!ms || snap.page_index >= ms->pages.size() || next_cue) {
            return false;
        }
        break;
    }
    case StoryFlowPhase::arc_ending: {
        const auto* ending = find_arc_ending_seed(snap.stage);
        if (!ending || snap.page_index >= ending->page_count || next_cue ||
            (next_cond != StoryScoreCondition::victory && next_cond != StoryScoreCondition::narrow_win)) {
            return false;
        }
        break;
    }
    case StoryFlowPhase::pre_match:
        if (snap.page_index != 0u || next_cond != StoryScoreCondition::any || next_cue) {
            return false;
        }
        break;
    case StoryFlowPhase::halftime:
        if (snap.page_index != 0u || next_cue ||
            (next_cond != StoryScoreCondition::leading &&
             next_cond != StoryScoreCondition::tied &&
             next_cond != StoryScoreCondition::trailing)) {
            return false;
        }
        break;
    case StoryFlowPhase::rival_showdown:
        if (snap.page_index != 0u || next_cond != StoryScoreCondition::any) {
            return false;
        }
        break;
    case StoryFlowPhase::post_match:
        if (snap.page_index != 0u || next_cue ||
            (next_cond != StoryScoreCondition::victory &&
             next_cond != StoryScoreCondition::narrow_win &&
             next_cond != StoryScoreCondition::defeat_retry)) {
            return false;
        }
        break;
    case StoryFlowPhase::in_play:
    case StoryFlowPhase::completed:
        if (snap.page_index != 0u || snap.dwell_total != 0u || snap.dwell_remaining != 0u || next_cue) {
            return false;
        }
        break;
    case StoryFlowPhase::idle:
    default:
        return false;
    }

    // Apply custom-pack state if restoring a vanilla snapshot onto a controller with overrides.
    if (!snap_has_custom && has_custom_pack_) {
        has_custom_pack_ = false;
        custom_pack_id_.clear();
        overridden_beats_.clear();
    }

    // Commit validated snapshot state atomically with zero allocations.
    stage_ = next_stage;
    phase_ = next_phase;
    score_condition_ = next_cond;
    language_ = next_lang;
    auto_advance_enabled_ = next_auto;
    special_cue_active_ = next_cue;
    skipped_ = next_skipped;
    dwell_total_ = snap.dwell_total;
    dwell_remaining_ = snap.dwell_remaining;
    scene_player_.reset();
    arc_ending_page_index_ = 0u;
    active_beat_ = nullptr;

    if (next_phase == StoryFlowPhase::milestone_intro) {
        (void)scene_player_.start_scene(snap.stage);
        for (std::uint16_t p = 0u; p < snap.page_index; ++p) {
            (void)scene_player_.advance_page();
        }
    } else if (next_phase == StoryFlowPhase::arc_ending) {
        arc_ending_page_index_ = snap.page_index;
    } else if (next_phase == StoryFlowPhase::pre_match) {
        next_beat = resolve_beat_ptr(StoryBeatKind::pre_match, StoryScoreCondition::any);
        active_beat_ = next_beat;
    } else if (next_phase == StoryFlowPhase::halftime) {
        next_beat = resolve_beat_ptr(StoryBeatKind::halftime, next_cond);
        active_beat_ = next_beat;
    } else if (next_phase == StoryFlowPhase::rival_showdown) {
        next_beat = resolve_beat_ptr(StoryBeatKind::rival_showdown, StoryScoreCondition::any);
        active_beat_ = next_beat;
    } else if (next_phase == StoryFlowPhase::post_match) {
        next_beat = resolve_beat_ptr(StoryBeatKind::post_match, next_cond);
        active_beat_ = next_beat;
    }

    return true;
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

    if (phase_ == StoryFlowPhase::arc_ending) {
        const auto* ending = find_arc_ending_seed(stage_->stage);
        if (ending && arc_ending_page_index_ < ending->page_count) {
            const auto& pg = ending->pages[arc_ending_page_index_];
            out.active = true;
            out.skippable = true;
            out.has_arc_ending = true;
            out.page_index = arc_ending_page_index_;
            out.page_count = ending->page_count;
            out.scene_or_beat_id = ending->scene_id;
            out.speaker_id = pg.speaker_id;
            out.speaker_name = (language_ == ClassicLanguage::arabic)
                ? std::string_view(pg.speaker_ar)
                : ((language_ == ClassicLanguage::japanese)
                    ? std::string_view(pg.speaker_ja)
                    : std::string_view(pg.speaker_en));
            out.portrait_expression = pg.expression;
            out.dialogue_text = (language_ == ClassicLanguage::arabic)
                ? std::string_view(pg.text_ar)
                : ((language_ == ClassicLanguage::japanese)
                    ? std::string_view(pg.text_ja)
                    : std::string_view(pg.text_en));
            out.bgm_theme = pg.bgm_theme;
            out.sfx_cue = pg.sfx_cue;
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
