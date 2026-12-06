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
constexpr std::uint16_t kFlagTacticalHintPinned = 1u << 4u;
constexpr std::uint16_t kFlagPasswordPromptOpen = 1u << 5u;
constexpr std::uint16_t kLastChoiceShift = 6u;
constexpr std::uint16_t kLastChoiceMask = 0x7u << kLastChoiceShift;
constexpr std::uint16_t kAllKnownFlags =
    kFlagAutoAdvance | kFlagSpecialCueActive | kFlagSkipped | kFlagHasCustomPack |
    kFlagTacticalHintPinned | kFlagPasswordPromptOpen | kLastChoiceMask;

struct StoryChoiceSeed {
    CampaignStoryChoiceAction action;
    const char* id;
    const char* label_en;
    const char* label_ar;
    const char* label_ja;
};

constexpr std::array<StoryChoiceSeed, 4> kStoryChoiceSeeds{{
    {
        CampaignStoryChoiceAction::next_stage,
        "next_stage",
        "Next Stage",
        "المرحلة التالية",
        "次のステージへ"
    },
    {
        CampaignStoryChoiceAction::review_tactics,
        "review_tactics",
        "Review Tactics",
        "مراجعة التكتيك",
        "作戦を確認"
    },
    {
        CampaignStoryChoiceAction::view_campaign_password,
        "view_campaign_password",
        "View Campaign Password",
        "عرض كلمة مرور الحملة",
        "パスワードを見る"
    },
    {
        CampaignStoryChoiceAction::retry_match,
        "retry_match",
        "Retry Match",
        "إعادة المباراة",
        "試合をやり直す"
    }
}};

CampaignStoryChoice make_story_choice(
    CampaignStoryChoiceAction action,
    ClassicLanguage language) noexcept {
    for (const auto& seed : kStoryChoiceSeeds) {
        if (seed.action == action) {
            CampaignStoryChoice c{};
            c.action = seed.action;
            c.enabled = true;
            c.right_to_left = is_story_language_rtl(language);
            c.id = seed.id;
            c.label_en = seed.label_en;
            c.label_ar = seed.label_ar;
            c.label_ja = seed.label_ja;
            c.label = (language == ClassicLanguage::arabic)
                ? c.label_ar
                : ((language == ClassicLanguage::japanese) ? c.label_ja : c.label_en);
            return c;
        }
    }
    return CampaignStoryChoice{};
}

void populate_choices_for_state(
    const CampaignStageStory* stage,
    StoryFlowPhase phase,
    StoryScoreCondition cond,
    ClassicLanguage language,
    std::array<CampaignStoryChoice, 4>& out_choices,
    std::size_t& out_count) noexcept {
    out_choices.fill(CampaignStoryChoice{});
    out_count = 0u;
    if (!stage) {
        return;
    }

    auto push_choice = [&](CampaignStoryChoiceAction action) noexcept {
        if (out_count < out_choices.size()) {
            out_choices[out_count++] = make_story_choice(action, language);
        }
    };

    const bool won_stage =
        cond == StoryScoreCondition::victory || cond == StoryScoreCondition::narrow_win;

    switch (phase) {
    case StoryFlowPhase::halftime:
        push_choice(CampaignStoryChoiceAction::review_tactics);
        push_choice(CampaignStoryChoiceAction::retry_match);
        break;
    case StoryFlowPhase::post_match:
        if (won_stage) {
            push_choice(CampaignStoryChoiceAction::next_stage);
            push_choice(CampaignStoryChoiceAction::review_tactics);
            push_choice(CampaignStoryChoiceAction::view_campaign_password);
            push_choice(CampaignStoryChoiceAction::retry_match);
        } else if (cond == StoryScoreCondition::defeat_retry) {
            push_choice(CampaignStoryChoiceAction::retry_match);
            push_choice(CampaignStoryChoiceAction::review_tactics);
            push_choice(CampaignStoryChoiceAction::view_campaign_password);
        }
        break;
    case StoryFlowPhase::arc_ending:
        push_choice(CampaignStoryChoiceAction::next_stage);
        push_choice(CampaignStoryChoiceAction::view_campaign_password);
        push_choice(CampaignStoryChoiceAction::retry_match);
        break;
    case StoryFlowPhase::completed:
        if (won_stage) {
            if (stage->stage < kMaxCampaignStoryStage) {
                push_choice(CampaignStoryChoiceAction::next_stage);
            }
            push_choice(CampaignStoryChoiceAction::view_campaign_password);
            push_choice(CampaignStoryChoiceAction::retry_match);
        } else {
            push_choice(CampaignStoryChoiceAction::retry_match);
            push_choice(CampaignStoryChoiceAction::review_tactics);
            push_choice(CampaignStoryChoiceAction::view_campaign_password);
        }
        break;
    case StoryFlowPhase::idle:
    case StoryFlowPhase::milestone_intro:
    case StoryFlowPhase::pre_match:
    case StoryFlowPhase::in_play:
    case StoryFlowPhase::rival_showdown:
    default:
        break;
    }
}

std::string_view language_code(ClassicLanguage language) noexcept {
    switch (language) {
    case ClassicLanguage::english: return "en";
    case ClassicLanguage::arabic: return "ar";
    case ClassicLanguage::japanese: return "ja";
    }
    return "en";
}

class JsonSpanWriter {
public:
    explicit JsonSpanWriter(char* buf = nullptr) noexcept : buf_(buf) {}

    std::size_t size() const noexcept { return pos_; }

    void write_char(char ch) noexcept {
        if (buf_) {
            buf_[pos_] = ch;
        }
        ++pos_;
    }

    void write_raw(std::string_view sv) noexcept {
        if (buf_ && !sv.empty()) {
            std::memcpy(buf_ + pos_, sv.data(), sv.size());
        }
        pos_ += sv.size();
    }

    void write_bool(bool value) noexcept {
        write_raw(value ? "true" : "false");
    }

    void write_uint(std::uint64_t value) noexcept {
        char tmp[24];
        std::size_t len = 0u;
        do {
            tmp[len++] = static_cast<char>('0' + (value % 10u));
            value /= 10u;
        } while (value != 0u);
        for (std::size_t i = 0u; i < len; ++i) {
            write_char(tmp[len - 1u - i]);
        }
    }

    void write_escaped_string(std::string_view sv) noexcept {
        static constexpr char kHex[] = "0123456789abcdef";
        write_char('"');
        for (const char raw : sv) {
            const unsigned char c = static_cast<unsigned char>(raw);
            switch (c) {
            case '"': write_raw("\\\""); break;
            case '\\': write_raw("\\\\"); break;
            case '\b': write_raw("\\b"); break;
            case '\f': write_raw("\\f"); break;
            case '\n': write_raw("\\n"); break;
            case '\r': write_raw("\\r"); break;
            case '\t': write_raw("\\t"); break;
            default:
                if (c < 0x20u) {
                    write_raw("\\u00");
                    write_char(kHex[(c >> 4u) & 0xFu]);
                    write_char(kHex[c & 0xFu]);
                } else {
                    write_char(raw);
                }
                break;
            }
        }
        write_char('"');
    }

    void write_kv_str(std::string_view key, std::string_view val, bool comma = true) noexcept {
        write_escaped_string(key);
        write_char(':');
        write_escaped_string(val);
        if (comma) {
            write_char(',');
        }
    }

    void write_kv_uint(std::string_view key, std::uint64_t val, bool comma = true) noexcept {
        write_escaped_string(key);
        write_char(':');
        write_uint(val);
        if (comma) {
            write_char(',');
        }
    }

    void write_kv_bool(std::string_view key, bool val, bool comma = true) noexcept {
        write_escaped_string(key);
        write_char(':');
        write_bool(val);
        if (comma) {
            write_char(',');
        }
    }

private:
    char* buf_ = nullptr;
    std::size_t pos_ = 0u;
};

void serialize_view_json(const ClassicStoryFlowView& view, JsonSpanWriter& w) noexcept {
    w.write_char('{');
    w.write_kv_uint("stage", view.stage);
    w.write_kv_uint("opponent_team_id", view.opponent_team_id);
    w.write_kv_str("arc", to_string(view.arc));
    w.write_kv_str("arc_title", view.arc_title);
    w.write_kv_str("stage_title", view.stage_title);
    w.write_kv_str("opponent_name", view.opponent_name);
    w.write_kv_str("phase", to_string(view.phase));
    w.write_kv_str("score_condition", to_string(view.score_condition));
    w.write_kv_str("language", language_code(view.language));
    w.write_kv_bool("right_to_left", view.right_to_left);
    w.write_kv_bool("active", view.active);
    w.write_kv_bool("skippable", view.skippable);
    w.write_kv_bool("skipped", view.skipped);
    w.write_kv_bool("auto_advance_enabled", view.auto_advance_enabled);
    w.write_kv_uint("page_index", view.page_index);
    w.write_kv_uint("page_count", view.page_count);
    w.write_kv_str("scene_or_beat_id", view.scene_or_beat_id);
    w.write_kv_str("speaker_id", view.speaker_id);
    w.write_kv_str("speaker_name", view.speaker_name);
    w.write_kv_str("portrait_expression", to_string(view.portrait_expression));
    w.write_kv_str("bgm_theme", view.bgm_theme);
    w.write_kv_str("sfx_cue", view.sfx_cue);
    w.write_kv_uint("dwell_frames", view.dwell_frames_total);
    w.write_kv_uint("dwell_frames_remaining", view.dwell_frames_remaining);
    w.write_kv_str("text", view.dialogue_text);
    w.write_kv_bool("has_tactical_hint", view.has_tactical_hint);
    w.write_kv_str("tactical_hint", view.tactical_hint);
    w.write_kv_bool("has_next_stage_teaser", view.has_next_stage_teaser);
    w.write_kv_str("next_stage_teaser", view.next_stage_teaser);
    w.write_kv_bool("has_special_cue", view.has_special_cue);
    w.write_kv_str("special_cue_id", view.special_cue_id);
    w.write_kv_str("special_cue_move_key", view.special_cue_move_key);
    w.write_kv_str("special_cue_caption", view.special_cue_caption);
    w.write_kv_bool("password_prompt_open", view.password_prompt_open);
    w.write_kv_str("last_choice_action", to_string(view.last_choice_action));
    w.write_raw("\"choices\":[");
    for (std::size_t i = 0u; i < view.choice_count && i < view.choices.size(); ++i) {
        if (i > 0u) {
            w.write_char(',');
        }
        const auto& ch = view.choices[i];
        w.write_char('{');
        w.write_kv_str("action", to_string(ch.action));
        w.write_kv_bool("enabled", ch.enabled);
        w.write_kv_bool("right_to_left", ch.right_to_left);
        w.write_kv_str("label", ch.label);
        w.write_kv_str("label_en", ch.label_en);
        w.write_kv_str("label_ar", ch.label_ar);
        w.write_kv_str("label_ja", ch.label_ja, false);
        w.write_char('}');
    }
    w.write_raw("]}");
}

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

std::string_view to_string(CampaignStoryChoiceAction action) noexcept {
    switch (action) {
    case CampaignStoryChoiceAction::none: return "none";
    case CampaignStoryChoiceAction::next_stage: return "next_stage";
    case CampaignStoryChoiceAction::review_tactics: return "review_tactics";
    case CampaignStoryChoiceAction::view_campaign_password: return "view_campaign_password";
    case CampaignStoryChoiceAction::retry_match: return "retry_match";
    }
    return "none";
}

bool has_campaign_arc_ending(std::uint8_t stage) noexcept {
    return find_arc_ending_seed(stage) != nullptr;
}

std::size_t campaign_arc_ending_page_count(std::uint8_t stage) noexcept {
    const auto* seed = find_arc_ending_seed(stage);
    return seed ? seed->page_count : 0u;
}

const CampaignStoryChoice* find_story_choice(
    const ClassicStoryFlowView& view,
    CampaignStoryChoiceAction action) noexcept {
    for (std::size_t i = 0u; i < view.choice_count && i < view.choices.size(); ++i) {
        if (view.choices[i].action == action) {
            return &view.choices[i];
        }
    }
    return nullptr;
}

bool export_story_flow_state_json(
    const ClassicStoryFlowView& view,
    char* out_buf,
    std::size_t out_cap,
    std::size_t* bytes_written_out) noexcept {
    JsonSpanWriter measure(nullptr);
    serialize_view_json(view, measure);
    const std::size_t required = measure.size();
    if (bytes_written_out) {
        *bytes_written_out = required;
    }
    if (!out_buf || required + 1u > out_cap) {
        return false;
    }
    JsonSpanWriter writer(out_buf);
    serialize_view_json(view, writer);
    out_buf[required] = '\0';
    return true;
}

bool export_story_flow_state_json(
    const ClassicStoryFlowController& controller,
    char* out_buf,
    std::size_t out_cap,
    std::size_t* bytes_written_out) noexcept {
    return export_story_flow_state_json(
        controller.current_view(), out_buf, out_cap, bytes_written_out);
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
    tactical_hint_pinned_ = false;
    password_prompt_open_ = false;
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
    tactical_hint_pinned_ = false;
    password_prompt_open_ = false;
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
    tactical_hint_pinned_ = false;
    password_prompt_open_ = false;
    last_choice_action_ = CampaignStoryChoiceAction::none;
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
        tactical_hint_pinned_ = false;
        password_prompt_open_ = false;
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
        tactical_hint_pinned_ = false;
        password_prompt_open_ = false;
        dwell_total_ = 0u;
        dwell_remaining_ = 0u;
        phase_ = StoryFlowPhase::completed;
        return true;
    }
    case StoryFlowPhase::arc_ending: {
        const auto* ending = find_arc_ending_seed(stage_->stage);
        if (ending && arc_ending_page_index_ + 1u < ending->page_count) {
            ++arc_ending_page_index_;
            password_prompt_open_ = false;
            dwell_total_ = ending->pages[arc_ending_page_index_].dwell_frames;
            dwell_remaining_ = dwell_total_;
            return true;
        }
        arc_ending_page_index_ = 0u;
        tactical_hint_pinned_ = false;
        password_prompt_open_ = false;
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

bool ClassicStoryFlowController::select_choice(CampaignStoryChoiceAction action) noexcept {
    if (!stage_ || action == CampaignStoryChoiceAction::none) {
        return false;
    }

    std::array<CampaignStoryChoice, 4> choices{};
    std::size_t choice_count = 0u;
    populate_choices_for_state(stage_, phase_, score_condition_, language_, choices, choice_count);

    bool allowed = false;
    for (std::size_t i = 0u; i < choice_count; ++i) {
        if (choices[i].action == action && choices[i].enabled) {
            allowed = true;
            break;
        }
    }
    if (!allowed) {
        return false;
    }

    switch (action) {
    case CampaignStoryChoiceAction::review_tactics:
        tactical_hint_pinned_ = true;
        password_prompt_open_ = false;
        last_choice_action_ = action;
        dwell_remaining_ = dwell_total_;
        return true;
    case CampaignStoryChoiceAction::view_campaign_password:
        password_prompt_open_ = true;
        last_choice_action_ = action;
        dwell_remaining_ = dwell_total_;
        return true;
    case CampaignStoryChoiceAction::retry_match: {
        const std::uint8_t cur_stage = stage_->stage;
        if (!begin_stage(cur_stage, false)) {
            return false;
        }
        last_choice_action_ = action;
        return true;
    }
    case CampaignStoryChoiceAction::next_stage:
        if (phase_ == StoryFlowPhase::post_match && enter_arc_ending_phase()) {
            last_choice_action_ = action;
            return true;
        }
        if (phase_ == StoryFlowPhase::arc_ending && stage_->stage >= kMaxCampaignStoryStage) {
            arc_ending_page_index_ = 0u;
            tactical_hint_pinned_ = false;
            password_prompt_open_ = false;
            dwell_total_ = 0u;
            dwell_remaining_ = 0u;
            phase_ = StoryFlowPhase::completed;
            last_choice_action_ = action;
            return true;
        }
        if (stage_->stage < kMaxCampaignStoryStage) {
            const std::uint8_t next_s = static_cast<std::uint8_t>(stage_->stage + 1u);
            if (!begin_stage(next_s, true)) {
                return false;
            }
            last_choice_action_ = action;
            return true;
        }
        return false;
    case CampaignStoryChoiceAction::none:
    default:
        return false;
    }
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
        tactical_hint_pinned_ = false;
        password_prompt_open_ = false;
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
        tactical_hint_pinned_ = false;
        password_prompt_open_ = false;
        dwell_total_ = 0u;
        dwell_remaining_ = 0u;
        phase_ = StoryFlowPhase::completed;
        skipped_ = true;
        return true;
    }
    case StoryFlowPhase::arc_ending:
        arc_ending_page_index_ = 0u;
        tactical_hint_pinned_ = false;
        password_prompt_open_ = false;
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
    last_choice_action_ = CampaignStoryChoiceAction::none;
    dwell_total_ = 0u;
    dwell_remaining_ = 0u;
    special_cue_active_ = false;
    skipped_ = false;
    tactical_hint_pinned_ = false;
    password_prompt_open_ = false;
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
    if (tactical_hint_pinned_) fl |= kFlagTacticalHintPinned;
    if (password_prompt_open_) fl |= kFlagPasswordPromptOpen;
    fl |= static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(last_choice_action_) & 0x7u) << kLastChoiceShift);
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
    const std::uint16_t raw_choice = (snap.flags & kLastChoiceMask) >> kLastChoiceShift;
    if (raw_choice > static_cast<std::uint16_t>(CampaignStoryChoiceAction::retry_match)) {
        return false;
    }
    const auto next_choice = static_cast<CampaignStoryChoiceAction>(raw_choice);
    const bool next_auto = (snap.flags & kFlagAutoAdvance) != 0u;
    const bool next_cue = (snap.flags & kFlagSpecialCueActive) != 0u;
    const bool next_skipped = (snap.flags & kFlagSkipped) != 0u;
    const bool next_tactical_pinned = (snap.flags & kFlagTacticalHintPinned) != 0u;
    const bool next_password_open = (snap.flags & kFlagPasswordPromptOpen) != 0u;

    if (snap.stage == 0u) {
        if (next_phase != StoryFlowPhase::idle || snap.page_index != 0u ||
            snap.dwell_total != 0u || snap.dwell_remaining != 0u || next_cue || next_skipped ||
            next_tactical_pinned || next_password_open ||
            next_choice != CampaignStoryChoiceAction::none) {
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
    tactical_hint_pinned_ = next_tactical_pinned;
    password_prompt_open_ = next_password_open;
    last_choice_action_ = next_choice;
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
    out.password_prompt_open = password_prompt_open_;
    out.last_choice_action = last_choice_action_;
    out.dwell_frames_total = dwell_total_;
    out.dwell_frames_remaining = dwell_remaining_;

    if (!stage_) {
        return out;
    }

    out.stage = stage_->stage;
    out.opponent_team_id = stage_->opponent_team_id;
    out.arc = stage_->arc;
    out.arc_title = localized_story_text(stage_->arc_title, language_);
    out.stage_title = localized_story_text(stage_->stage_title, language_);
    out.opponent_name = localized_story_text(stage_->opponent_name, language_);
    populate_choices_for_state(
        stage_, phase_, score_condition_, language_, out.choices, out.choice_count);

    if (phase_ == StoryFlowPhase::completed && tactical_hint_pinned_) {
        out.has_tactical_hint = true;
        out.tactical_hint = localized_story_text(stage_->halftime_tactical_hint, language_);
    }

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

        if (phase_ == StoryFlowPhase::halftime || tactical_hint_pinned_) {
            out.has_tactical_hint = true;
            out.tactical_hint = localized_story_text(stage_->halftime_tactical_hint, language_);
        }
        if (phase_ == StoryFlowPhase::rival_showdown && special_cue_active_) {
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
