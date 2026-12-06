#include "captain/classic_campaign_story_catalog.hpp"

#include <array>
#include <stdexcept>
#include <unordered_set>

namespace captain {
namespace {

struct TextLiteral {
    const char* en;
    const char* ar;
    const char* ja;
};

struct SpeakerSeed {
    const char* id;
    TextLiteral name;
};

struct BeatSeed {
    StoryBeatKind kind;
    StoryScoreCondition score_condition;
    const char* speaker_id;
    StoryPortraitExpression expression;
    TextLiteral text;
};

struct SpecialCueSeed {
    const char* cue_id;
    const char* trigger_move_key;
    const char* speaker_id;
    StoryPortraitExpression expression;
    TextLiteral caption;
};

struct StageSeed {
    std::uint8_t stage;
    CampaignStoryArc arc;
    TextLiteral stage_title;
    TextLiteral opponent_name;
    const char* rival_ace_id;
    SpecialCueSeed rival_special_cue;
    std::array<BeatSeed, 8> beats;
};

constexpr std::array<TextLiteral, 3> kArcTitles{{
    {
        "São Paulo — Rio Cup",
        "ساو باولو — كأس ريو",
        "サンパウロ編・リオカップ"
    },
    {
        "Japan Youth — High School & Japan Cup",
        "شباب اليابان — بطولة المدارس وكأس اليابان",
        "全日本ユース編・全国大会とジャパンカップ"
    },
    {
        "World Youth — Qualifiers & World Finals",
        "شباب العالم — التصفيات والنهائيات العالمية",
        "ワールドユース編・アジア予選と世界大会"
    }
}};

constexpr SpeakerSeed kSpeakerSeeds[] = {
    {"tsubasa", {"Tsubasa Ozora", "تسوباسا أوزورا", "大空翼"}},
    {"roberto", {"Roberto Hongo", "روبرتو هونغو", "ロベルト本郷"}},
    {"misaki", {"Taro Misaki", "تارو ميساكي", "岬太郎"}},
    {"ishizaki", {"Ryo Ishizaki", "ريو إيشيزاكي", "石崎了"}},
    {"morisaki", {"Yuzo Morisaki", "يوزو موريساكي", "森崎有三"}},
    {"wakabayashi", {"Genzo Wakabayashi", "غينزو واكاباياشي", "若林源三"}},
    {"wakashimazu", {"Ken Wakashimazu", "كين واكاشيمازو", "若島津健"}},
    {"hyuga", {"Kojiro Hyuga", "كوجيرو هيوغا", "日向小次郎"}},
    {"misugi", {"Jun Misugi", "جون ميسوغي", "三杉淳"}},
    {"matsuyama", {"Hikaru Matsuyama", "هيكارو ماتسوياما", "松山光"}},
    {"jito", {"Hiroshi Jito", "هيروشي جيتو", "次藤洋"}},
    {"tachibana_kazuo", {"Kazuo Tachibana", "كازوو تاتشيبانا", "立花和夫"}},
    {"soda", {"Makoto Soda", "ماكوتو سودا", "早田誠"}},
    {"coach_mikami", {"Tatsuo Mikami", "تاتسو ميكامي", "見上辰夫"}},
    {"ribeiro", {"Fluminense Captain", "قائد فلومينينسي", "フルミネンセ主将"}},
    {"satrustegui", {"Satrustegui", "ساتروستيغي", "サトルステギ"}},
    {"da_silva", {"Da Silva", "دا سيلفا", "ダ・シルバ"}},
    {"toninho", {"Toninho", "تونينيو", "トニーニョ"}},
    {"zagallo", {"Zagallo", "زاغالو", "ザガロ"}},
    {"santana", {"Carlos Santana", "كارلوس سانتانا", "カルロス・サンターナ"}},
    {"ramcane", {"Ramcane", "رامكاني", "ラムカーネ"}},
    {"victorino", {"Ramon Victorino", "رامون فيكتورينو", "ラモン・ビクトリーノ"}},
    {"syria_captain", {"Syria Captain", "قائد منتخب سوريا", "シリア主将"}},
    {"ri_haisen", {"Ri Haisen", "لي هايسن", "李拝線"}},
    {"iran_ace", {"Iran Ace", "نجم منتخب إيران", "イランのエース"}},
    {"north_korea_ace", {"North Korea Ace", "نجم منتخب كوريا الشمالية", "北朝鮮のエース"}},
    {"saudi_ace", {"Saudi Arabia Ace", "نجم منتخب السعودية", "サウジアラビアのエース"}},
    {"sha_shungun", {"Cha In-Cheon", "تشا إن تشون", "車仁天"}},
    {"amaro", {"Amaro", "أمارو", "アマロ"}},
    {"maher", {"Maher", "ماهر", "マーヘル"}},
    {"robson", {"Robson", "روبسون", "ロブソン"}},
    {"rashin", {"Rashin", "راشين", "ラシーン"}},
    {"pierre", {"Elle Sid Pierre", "إيل سيد بيير", "エル・シド・ピエール"}},
    {"espadas", {"Ricardo Espadas", "ريكاردو إسباداس", "リカルド・エスパダス"}},
    {"hernandez", {"Gino Hernandez", "جينو هيرنانديز", "ジノ・ヘルナンデス"}},
    {"liberta", {"Liberta", "ليبرتا", "リベルタ"}},
    {"diaz", {"Juan Diaz", "خوان دياز", "ファン・ディアス"}},
    {"schneider", {"Karl-Heinz Schneider", "كارل هاينز شنايدر", "カール・ハインツ・シュナイダー"}},
    {"coimbra", {"Coimbra", "كوامبرا", "コインブラ"}}
};

const SpeakerSeed* find_speaker_seed(std::string_view speaker_id) noexcept {
    for (const auto& entry : kSpeakerSeeds) {
        if (speaker_id == entry.id) {
            return &entry;
        }
    }
    return nullptr;
}

CampaignStoryText to_story_text(const TextLiteral& lit) {
    return CampaignStoryText{lit.en, lit.ar, lit.ja};
}

constexpr StageSeed kStageSeeds[] = {
    // -----------------------------------------------------------------------
    // Act 1: Sao Paulo - Rio Cup (Stages 1..6)
    // -----------------------------------------------------------------------
    {
        1u, CampaignStoryArc::sao_paulo,
        {"Stage 1: Rio Cup Opener", "المرحلة \u20661\u2069: افتتاح كأس ريو", "第1戦・リオカップ開幕"},
        {"Fluminense", "فلومينينسي", "フルミネンセ"},
        "ribeiro",
        {"fluminense_drive_check", "power_mark", "ribeiro", StoryPortraitExpression::shouting, {
            "Ribeiro locks down #10!", "ريبيرو يغلق المساحة أمام رقم \u206610\u2069!", "リベイロが10番を徹底マーク！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "My first official match for São Paulo begins now. Let us win the Rio Cup!",
                "تبدأ الآن أولى مبارياتي الرسمية مع ساو باولو. لننطلق نحو لقب كأس ريو!",
                "サンパウロでの公式戦がいよいよ始まる。リオカップを勝ち取ろう！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "roberto", StoryPortraitExpression::smiling, {
                "Good lead, Tsubasa! Keep passing smoothly and save stamina for the second half.",
                "تقدم رائع يا تسوباسا! واصل التمرير السلس وادخر لياقتك للشوط الثاني.",
                "いいリードだ、翼！この調子でパスを回し、後半へ体力を残せ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "roberto", StoryPortraitExpression::neutral, {
                "Stay calm, Tsubasa. Link up with the wingers and unlock Fluminense's line.",
                "حافظ على هدوئك يا تسوباسا. تعاون مع الأجنحة لفتح دفاع فلومينينسي.",
                "落ち着け、翼。両翼と連携してフルミネンセの守備を崩すんだ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::shocked, {
                "We are behind in my debut?! No panic—push forward with fast one-twos!",
                "نحن متأخرون في مباراتي الأولى؟! لا توتر، لنندفع بتمريرات ثنائية سريعة!",
                "デビュー戦でリードを許すなんて！焦らずワンツーで追いつくぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "ribeiro", StoryPortraitExpression::shouting, {
                "So this is São Paulo's new #10! We will shut your Drive Shot down right here!",
                "إذن هذا هو صاحب القميص رقم \u206610\u2069 الجديد لساو باولو! سنوقف تسديدتك اللولبية هنا!",
                "こいつがサンパウロの新10番か！ドライブシュートはここで止めてみせる！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "A commanding first victory in Brazil! Every pass felt sharper under the Rio sun.",
                "فوز أول حاسم في البرازيل! كل تمريرة أصبحت أكثر دقة تحت شمس ريو.",
                "ブラジルでの快勝だ！リオの空の下でパスがどんどん繋がっていく。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "roberto", StoryPortraitExpression::determined, {
                "A tight 1-goal escape in round one. Sharpen your finishing before Corinthians.",
                "فوز صعب بفارق هدف واحد في الافتتاح. صوّب بدقة أكبر قبل مواجهة كورينثيانز.",
                "1点差の接戦を制したな。次はコリンチャンス、決定力をさらに高めろ。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::exhausted, {
                "Brazil's tempo caught us off guard... Let us regroup and win the rematch!",
                "أربكنا إيقاع البرازيل السريع... لنعد تنظيم صفوفنا وننتصر في الإعادة!",
                "ブラジルのテンポに押された……もう一度立て直してリベンジだ！"
            }}
        }}
    },
    {
        2u, CampaignStoryArc::sao_paulo,
        {"Stage 2: Midfield Clash", "المرحلة \u20662\u2069: صراع خط الوسط", "第2戦・中盤の攻防"},
        {"Corinthians", "كورينثيانز", "コリンチャンス"},
        "satrustegui",
        {"satrustegui_dynamite_header", "dynamite_header", "satrustegui", StoryPortraitExpression::shouting, {
            "Satrustegui rises for Dynamite Header!", "ساتروستيغي يرتقي للضربة الرأسية المتفجرة!", "サトルステギのダイナマイトヘッド発動！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "roberto", StoryPortraitExpression::determined, {
                "Corinthians packs the center circle around Satrustegui. Move the ball quickly.",
                "يضغط كورينثيانز في وسط الملعب حول ساتروستيغي. مرر الكرة بسرعة.",
                "コリンチャンスはサトルステギを中心に中盤を固めてくる。素早く回せ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "roberto", StoryPortraitExpression::smiling, {
                "Clean control in the center! Keep cutting off Satrustegui's aerial supply.",
                "سيطرة رائعة على الوسط! واصلوا قطع الإمداد الهوائي عن ساتروستيغي.",
                "中盤を支配しているぞ！サトルステギへの高いボールを封じ続けろ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::exhausted, {
                "Their pressing drains our legs fast. We need clean one-twos through the flanks.",
                "ضغطهم يستنزف طاقتنا بسرعة. نحتاج إلى تمريرات ثنائية متقنة عبر الأطراف.",
                "激しいプレスで体力を削られるな。サイドからのワンツーで打開しよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "roberto", StoryPortraitExpression::shouting, {
                "Satrustegui punished our loose mark! Tighten up and counter through the wings!",
                "عاقبنا ساتروستيغي على التراخي! شددوا الرقابة وارتدوا عبر الأجنحة!",
                "マークの甘さを突かれたな！締め直してサイドから反撃するぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "satrustegui", StoryPortraitExpression::shouting, {
                "Try stopping my Dynamite Header from inside the penalty area!",
                "حاولوا إيقاف رأسيتي المتفجرة من داخل منطقة الجزاء!",
                "ペナルティエリアからのダイナマイトヘッドを止めてみろ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "roberto", StoryPortraitExpression::smiling, {
                "Fine midfield composure. Keep refining that first-touch rhythm.",
                "انضباط رائع في خط الوسط. واصل تطوير إيقاع التمريرة الأولى.",
                "中盤の組み立てが冴えていたな。そのワンタッチのリズムを磨け。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::exhausted, {
                "Barely held off Satrustegui's late surge... That header shook the crossbar!",
                "تجاوزنا اندفاع ساتروستيغي بصعوبة... تلك الرأسية هزت العارضة!",
                "サトルステギの猛攻をギリギリ凌いだ……あのヘッドは凄まじかった！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "roberto", StoryPortraitExpression::neutral, {
                "Corinthians won the midfield battle. Recover stamina and strike earlier next time.",
                "كسب كورينثيانز معركة الوسط. استعيدوا اللياقة واضغطوا مبكراً في المرة القادمة.",
                "中盤の主導権を奪われたな。立て直して次こそ先手を奪え。"
            }}
        }}
    },
    {
        3u, CampaignStoryArc::sao_paulo,
        {"Stage 3: Iron Backline", "المرحلة \u20663\u2069: الجدار الدفاعي الصلب", "第3戦・鉄壁の守備網"},
        {"Grêmio", "غريميو", "グレミオ"},
        "da_silva",
        {"da_silva_iron_wall", "iron_block", "da_silva", StoryPortraitExpression::determined, {
            "Da Silva anchors Grêmio's iron wall!", "دا سيلفا يقود جدار غريميو الحديدي!", "ダ・シルバが鉄壁のブロックを発動！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "Grêmio's defense hasn't conceded easily all tournament. Time to test our attack!",
                "دفاع غريميو لم يستقبل أهدافاً بسهولة طوال البطولة. حان وقت اختبار هجومنا!",
                "グレミオの堅守は手強い。今の俺たちの攻撃がどこまで通用するか試そう！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "tsubasa", StoryPortraitExpression::smiling, {
                "We cracked their iron line! Keep pulling Da Silva wide to protect the lead.",
                "اخترقنا خطهم الحديدي! لنواصل سحب دا سيلفا نحو الأطراف للحفاظ على التقدم.",
                "鉄壁をこじ開けたぞ！このままダ・シルバを引き出してリードを広げよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::shocked, {
                "They blocked my Drive Shot right off the boot! Drag their center-backs wide.",
                "لقد صدوا تسديدتي اللولبية فور انطلاقها! يجب أن نسحب قلبي الدفاع نحو الأطراف.",
                "ドライブシュートを至近距離でブロックされた！相手のCBを外へ引き出さないと。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "roberto", StoryPortraitExpression::determined, {
                "Grêmio's wall is holding and they scored on the break. Attack in waves now!",
                "صمد جدار غريميو وسجلوا من مرتدة. هاجموا بموجات متتالية الآن!",
                "堅守からの一発に沈むな！全員で波状攻撃を仕掛けてこじ開けろ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "da_silva", StoryPortraitExpression::determined, {
                "Nobody crosses Grêmio's penalty line untouched, São Paulo!",
                "لن يعبر أحد خط دفاع غريميو دون قتال يا ساو باولو!",
                "グレミオのペナルティラインは誰にも越えさせないぞ、サンパウロ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "We tore open Grêmio's fortress with pure teamwork! Onward to the last four!",
                "فككنا حصن غريميو بالعمل الجماعي! إلى الدور نصف النهائي!",
                "チームワークでグレミオの要塞を打ち破った！堂々のベスト4進出だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::exhausted, {
                "What a bruising match... Every muscle aches, yet we edged into the semifinals!",
                "يا لها من مواجهة شاقة... لكننا عبرنا بشق الأنفس إلى نصف النهائي!",
                "厳しい戦いだった……体は重いけど、これで準決勝進出だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::determined, {
                "Grêmio's backline stood firm today. We will find the seam on our next attempt!",
                "صمد دفاع غريميو اليوم. سنجد الثغرة في محاولتنا القادمة!",
                "グレミオの壁は厚かった……だが次は必ず突破口を見つけてみせる！"
            }}
        }}
    },
    {
        4u, CampaignStoryArc::sao_paulo,
        {"Stage 4: Counterattack Storm", "المرحلة \u20664\u2069: عاصفة الهجمات المرتدة", "第4戦・電撃カウンター"},
        {"Palmeiras", "بالميراس", "パルメイラス"},
        "toninho",
        {"toninho_drive_shot", "drive_shot", "toninho", StoryPortraitExpression::shouting, {
            "Toninho fires a dipping Drive Shot!", "تونينيو يطلق تسديدة لولبية هابطة!", "トニーニョのドライブシュート炸裂！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "roberto", StoryPortraitExpression::neutral, {
                "Watch Toninho's long-range Drive Shot and Palmeiras's rapid wing transitions.",
                "راقب تسديدة تونينيو البعيدة وتحولات بالميراس السريعة على الأجنحة.",
                "トニーニョのロングドライブと両翼の速攻を警戒しろ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "roberto", StoryPortraitExpression::smiling, {
                "Great positioning! Keep denying Toninho clean shooting lanes from midfield.",
                "تمركز ممتاز! واصلوا إغلاق زوايا التسديد أمام تونينيو من وسط الملعب.",
                "ポジショニングがいいぞ！トニーニョに中盤から撃たせるな。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::determined, {
                "Keep our fullbacks balanced so their counters can't catch us out of position.",
                "لنحافظ على توازن الأظهرة حتى لا تفاجئنا هجماتهم المرتدة.",
                "サイドバックの戻りを徹底して、カウンターの隙を消そう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::shocked, {
                "Toninho's Drive Shot caught us! Press higher and take back the ball!",
                "باغتتنا تسديدة تونينيو اللولبية! اضغطوا للأمام لاستعادة الكرة!",
                "トニーニョのドライブを決められた！前線から奪い返して逆転するぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "toninho", StoryPortraitExpression::shouting, {
                "You aren't the only one with a dipping Drive Shot, Tsubasa!",
                "لست الوحيد الذي يتقن التسديدة اللولبية الهابطة يا تسوباسا!",
                "ドライブシュートはお前だけの武器じゃないぞ、翼！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "roberto", StoryPortraitExpression::smiling, {
                "Clean defensive reading and decisive finishing. One step closer to Flamengo.",
                "قراءة دفاعية ذكية وإنهاء حاسم. خطوة أقرب نحو مواجهة فلامنغو.",
                "守備の読みと決定力が噛み合ったな。決勝への道が見えてきた。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::determined, {
                "A razor-thin win over Palmeiras! Every counterattack kept us on edge.",
                "انتصار بفارق ضئيل على بالميراس! كل هجمة مرتدة أبقتنا على أعصابنا.",
                "パルメイラスに競り勝った！油断できないカウンターばかりだったな。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "roberto", StoryPortraitExpression::exhausted, {
                "Their counterattacks broke us down. Regroup and guard the flanks better!",
                "أنهكتنا هجماتهم المرتدة. لنستعد ونغلق الأطراف بشكل أفضل!",
                "速攻にやられたな……守備のバランスを整えてやり直そう！"
            }}
        }}
    },
    {
        5u, CampaignStoryArc::sao_paulo,
        {"Stage 5: Rio Cup Semifinal", "المرحلة \u20665\u2069: نصف نهائي كأس ريو", "第5戦・リオカップ準決勝"},
        {"Santos", "سانتوس", "サントス"},
        "zagallo",
        {"zagallo_double_eel", "double_eel", "zagallo", StoryPortraitExpression::shouting, {
            "Zagallo unleashes the Double Eel Cannon!", "زاغالو يطلق مدفع سانتوس المزدوج!", "ザガロのダブルイール砲が火を噴く！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "Semifinal against Santos! Only one victory separates us from the Maracanã final.",
                "نصف النهائي أمام سانتوس! فوز واحد فقط يفصلنا عن نهائي ماراكانا.",
                "準決勝はサントス戦！この一勝でマラカナンの決勝へ辿り着く！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "tsubasa", StoryPortraitExpression::smiling, {
                "We lead the semifinal! Stay sharp—Santos attacks relentlessly until the final whistle.",
                "نتقدم في نصف النهائي! ابقوا متيقظين ففريق سانتوس لا يتوقف عن الهجوم.",
                "準決勝をリードして折り返した！サントスの反撃に備えて気を抜くな。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "roberto", StoryPortraitExpression::shouting, {
                "Push the pace in the second half! Force Santos onto the back foot!",
                "ارفعوا الإيقاع في الشوط الثاني! أجبروا سانتوس على التراجع للدفاع!",
                "後半はさらにテンポを上げろ！サントスを自陣に押し込め！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "roberto", StoryPortraitExpression::determined, {
                "Santos hit first, but 45 minutes remain. Trust your Drive Shot, Tsubasa!",
                "سجل سانتوس أولاً، لكن أمامنا \u206645\u2069 دقيقة. ثق بتسديدتك اللولبية يا تسوباسا!",
                "先制されたが残り45分ある。翼、お前のドライブシュートを信じろ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "zagallo", StoryPortraitExpression::determined, {
                "Taste the power of Santos's Double Eel Cannon!",
                "تذوقوا قوة مدفع سانتوس المزدوج!",
                "サントス伝統の攻撃、ダブルイール砲を受けてみろ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "We made it to the Rio Cup Final! Now Carlos Santana awaits us!",
                "لقد بلغنا نهائي كأس ريو! الآن ينتظرنا كارلوس سانتانا!",
                "やった、リオカップ決勝進出だ！待っていろ、カルロス・サンターナ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::exhausted, {
                "What a nerve-wracking semifinal! One goal carried us to Maracanã!",
                "يا له من نصف نهائي عصيب! هدف واحد حملنا إلى ملعب ماراكانا!",
                "息詰まる準決勝だった……この1点でマラカナンの決勝へ進める！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "roberto", StoryPortraitExpression::shocked, {
                "Santos denied us the final! Catch our breath and fight back into the bracket!",
                "حرمنا سانتوس من النهائي! لنلتقط أنفاسنا ونعود للفوز في الإعادة!",
                "サントスに決勝を阻まれたか……切り替えてもう一戦挑むぞ！"
            }}
        }}
    },
    {
        6u, CampaignStoryArc::sao_paulo,
        {"Stage 6: Rio Cup Final", "المرحلة \u20666\u2069: نهائي كأس ريو", "第6戦・リオカップ決勝"},
        {"Flamengo", "فلامنغو", "フラメンゴ"},
        "santana",
        {"santana_mirage_shot", "mirage_shot", "santana", StoryPortraitExpression::determined, {
            "Santana curves the Mirage Shot!", "سانتانا يطلق تسديدة السراب!", "サンターナのミラージュシュート！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "The Rio Cup Final against Flamengo! Let us settle this duel with Carlos Santana!",
                "نهائي كأس ريو أمام فلامنغو! لنحسم هذا التحدي أمام كارلوس سانتانا!",
                "リオカップ決勝、対フラメンゴ戦！カルロス・サンターナとの決着をつける時だ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "tsubasa", StoryPortraitExpression::determined, {
                "We are ahead in the final, yet Santana's eyes haven't blinked. Don't drop for a second!",
                "نتقدم في النهائي، لكن سانتانا لم يلين للحظة. لا تتراجعوا ثانية واحدة!",
                "決勝でリードしている……だがサンターナの目はまだ死んでいない。油断するな！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "roberto", StoryPortraitExpression::shocked, {
                "Santana's precision is unreal! Tsubasa, unleash everything you trained for in Brazil!",
                "دقة سانتانا مذهلة! تسوباسا، أطلق كل ما تدربت عليه في البرازيل!",
                "サンターナの精度は凄まじい……翼、ブラジルで磨いた全てを解き放て！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::exhausted, {
                "Santana's Mirage Shot tore past us... Football isn't cold math—we will turn this around!",
                "اخترقتنا تسديدة السراب... كرة القدم ليست أرقاماً باردة وسنقلب النتيجة!",
                "ミラージュシュートにやられた……サッカーは計算じゃない、後半で覆す！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "santana", StoryPortraitExpression::determined, {
                "Football is pure calculation. Your emotion cannot stop my Mirage Shot!",
                "كرة القدم حسابات دقيقة، وحماسك لن يوقف تسديدة السراب الخاصة بي!",
                "サッカーは計算だ。お前の情熱程度で僕のミラージュシュートは止められない！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "Rio Cup Champions! Look, Santana—football truly is our friend!",
                "أبطال كأس ريو! انظر يا سانتانا، كرة القدم حقاً صديقتنا!",
                "リオカップ優勝！見たかサンターナ、サッカーは俺たちの友達なんだ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "santana", StoryPortraitExpression::neutral, {
                "Only one goal separated us... Yet your smile on the pitch taught me something new.",
                "فارق هدف واحد فقط فصل بيننا... لكن ابتسامتك في الملعب علمتني درساً جديداً.",
                "わずか1点差……だがお前の笑顔が、僕にサッカーの本当の姿を見せてくれた。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::determined, {
                "Santana took the trophy this time. I won't leave Rio without beating Flamengo!",
                "نال سانتانا الكأس هذه المرة. لن أغادر ريو قبل هزيمة فلامنغو!",
                "サンターナに優勝を奪われた……このままじゃ終われない、再挑戦だ！"
            }}
        }}
    },

    // -----------------------------------------------------------------------
    // Act 2: Japan Youth - High School Nationals & Japan Cup (Stages 7..15)
    // -----------------------------------------------------------------------
    {
        7u, CampaignStoryArc::japan_youth,
        {"Stage 7: High School Kickoff", "المرحلة \u20667\u2069: افتتاح بطولة المدارس", "第7戦・全国高校大会開幕"},
        {"Kunimi Gakuin", "أكاديمية كونيمي", "国見学院"},
        "jito",
        {"jito_power_defense", "power_tackle", "jito", StoryPortraitExpression::shouting, {
            "Jito crashes in with Power Defense!", "جيتو يندفع بتدخل بدني ساحق!", "次藤のパワーディフェンス炸裂！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "misaki", StoryPortraitExpression::determined, {
                "Tsubasa is fighting in Brazil, so Nankatsu must prove we can carry Japan on our own!",
                "تسوباسا يقاتل في البرازيل، وعلينا في نانكاتسو إثبات قدرتنا على حمل الراية!",
                "翼くんがブラジルで戦っている間、南葛の力は俺たちが守ってみせる！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "misaki", StoryPortraitExpression::smiling, {
                "Our passing is beating Jito's tackles cleanly. Keep moving off the ball!",
                "تمريراتنا تتفوق على التحامات جيتو بوضوح. واصلوا التحرك دون كرة!",
                "パス回しで次藤くんを振り切れているぞ！後半も動きを止めずにいこう！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "ishizaki", StoryPortraitExpression::exhausted, {
                "Ugh, Jito hits like a freight train! My ribs are bruised just blocking him!",
                "آه، اصطدام جيتو كالجدار المتحرك! بالكاد صمدنا في الشوط الأول!",
                "うわっ、次藤のタックル重すぎるだろ！前半だけでボロボロだぜ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "ishizaki", StoryPortraitExpression::shocked, {
                "Kunimi took the lead! Stop charging straight into Jito and pass around him!",
                "تقدمت كونيمي! لا تصطدموا بجيتو مباشرة بل مرروا من حوله!",
                "先制されたぞ！次藤に正面から突っ込むな、パスでかわすんだ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "jito", StoryPortraitExpression::shouting, {
                "Without Ozora, Nankatsu won't get past my Power Defense!",
                "من دون أوزورا، لن تعبر نانكاتسو خط دفاعي القوي!",
                "大空がいねえ南葛なんぞ、俺のパワーディフェンスで吹き飛ばしてやるたい！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "misaki", StoryPortraitExpression::smiling, {
                "Quick passing beat brute strength! Well fought, everyone!",
                "التمرير السريع تفوق على القوة البدنية! أحسنتم جميعاً!",
                "スピードとパスワークが勝利を呼んだ！みんなよく頑張った！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "ishizaki", StoryPortraitExpression::exhausted, {
                "Phew! That 1-goal win cost every drop of sweat we had against Jito!",
                "أوف! هذا الفوز بفارق هدف واحد استنزف كل قطرة عرق أمام جيتو!",
                "ふぅ……次藤相手に1点差で勝ち切ったのはデカいぜ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "misaki", StoryPortraitExpression::determined, {
                "We cannot exit in round one while Tsubasa watches from Brazil. Let us try again!",
                "لا يمكننا الخروج من الدور الأول وتسوباسا يراقبنا من البرازيل. لنعد المحاولة!",
                "初戦で負けるわけにはいかない！翼くんのためにも再戦だ！"
            }}
        }}
    },
    {
        8u, CampaignStoryArc::japan_youth,
        {"Stage 8: Skylab Duel", "المرحلة \u20668\u2069: تحدي الإعصار الجوي", "第8戦・空中戦スカイラブ"},
        {"Akita Shoko", "أكيتا التجارية", "秋田商工"},
        "tachibana_kazuo",
        {"tachibana_skylab_hurricane", "skylab_hurricane", "tachibana_kazuo", StoryPortraitExpression::shouting, {
            "Tachibana Twins launch Skylab Hurricane!", "التوأمان تاتشيبانا يطلقان إعصار سكاي لاب!", "立花兄弟のスカイラブハリケーン！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "ishizaki", StoryPortraitExpression::shocked, {
                "Watch the skies! The Tachibana twins are ready to launch the Skylab Hurricane!",
                "راقبوا السماء! الشقيقان تاتشيبانا يستعدان لإطلاق إعصار سكاي لاب!",
                "上空を警戒しろ！立花兄弟がスカイラブハリケーンを狙ってるぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "ishizaki", StoryPortraitExpression::smiling, {
                "We shut down their aerial lane and took the lead! Keep those crosses blocked!",
                "أغلقنا مجالهم الجوي وتقدمنا! واصلوا منع الكرات العرضية!",
                "空中戦を封じてリードだ！後半もクロスを上げさせるなよ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "misaki", StoryPortraitExpression::determined, {
                "Mark their crossing lanes tight so they never get space near our box.",
                "أغلقوا مسارات العرضيات بإحكام حتى لا يجدوا مساحة قرب منطقتنا.",
                "ゴール前で飛ばせないよう、クロスの出どころを徹底して潰そう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "morisaki", StoryPortraitExpression::shocked, {
                "Skylab Hurricane flew right over our wall! Stay tighter on Kazuo and Masao!",
                "طار إعصار سكاي لاب فوق حائطنا! التزموا برقابة كازوو وماساو عن قرب!",
                "頭上を越えられた！和夫と政夫の二人を自由に飛ばせるな！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "tachibana_kazuo", StoryPortraitExpression::shouting, {
                "Here we fly, Masao! Nothing beats our twin aerial combination!",
                "لننطلق في الهواء يا ماساو! لا شيء يوقف ثنائيتنا الجوية!",
                "いくぞ政夫！俺たち双子の空中殺法を受けてみろ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "ishizaki", StoryPortraitExpression::smiling, {
                "We grounded the Skylab attack! On to the quarterfinals!",
                "أبطلنا الهجوم الجوي بنجاح! إلى ربع النهائي!",
                "スカイラブを封じ込めたぞ！これで準々決勝進出だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "misaki", StoryPortraitExpression::exhausted, {
                "One clean interception at the end saved the match. Those twins never stay down!",
                "قطع حاسم في الدقائق الأخيرة أنقذ المباراة. هذا الثنائي لا يهدأ!",
                "最後のインターセプトが効いた……立花兄弟は本当に手強かった！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "ishizaki", StoryPortraitExpression::determined, {
                "We lost the air battle today. Time to ground their wings in the rematch!",
                "خسرنا معركة السماء اليوم. حان وقت إيقاف أجنحتهما في الإعادة!",
                "空中戦でやられたか……次は絶対にスカイラブを止めてやる！"
            }}
        }}
    },
    {
        9u, CampaignStoryArc::japan_youth,
        {"Stage 9: Razor Wing Battle", "المرحلة \u20669\u2069: معركة الجناح القاطع", "第9戦・カミソリとの対決"},
        {"Tatsunami High", "ثانوية تاتسونامي", "立浪高校"},
        "soda",
        {"soda_razor_shot", "razor_shot", "soda", StoryPortraitExpression::determined, {
            "Soda bends the Razor Shot!", "سودا يطلق التسديدة القاطعة المنحرفة!", "早田のカミソリシュートが曲がる！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "misaki", StoryPortraitExpression::determined, {
                "Makoto Soda's Razor Shot curves violently late. Keep our defenders alert!",
                "تسديدة ماكوتو سودا الحادة تنحرف بقوة في اللحظة الأخيرة. انتبهوا!",
                "早田誠のカミソリシュートは鋭く曲がる。最後まで目を離すな！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "misaki", StoryPortraitExpression::smiling, {
                "Great job reading Soda's flank runs! Keep switching sides cleanly.",
                "عمل رائع في قراءة انطلاقات سودا! واصلوا تغيير اللعب بسلاسة.",
                "早田のサイド攻撃をよく読めているぞ！この調子でいこう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "morisaki", StoryPortraitExpression::shocked, {
                "That spin fooled my eyes! I have to track the ball's curve until the final inch.",
                "دوران الكرة كاد يخدعني! يجب أن أراقب انحناءها حتى اللحظة الأخيرة.",
                "あの曲がり方は読めなかった！最後の瞬間まで球筋を見極めないと！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "morisaki", StoryPortraitExpression::exhausted, {
                "The Razor Shot sliced past my fingertips! Help me close down the right wing!",
                "انزلقت التسديدة القاطعة بجوار يدي! ساعدوني في إغلاق الجناح!",
                "カミソリシュートに指先をかすめられた！サイドを締め直してくれ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "soda", StoryPortraitExpression::determined, {
                "Try getting past my Razor Tackle, Nankatsu #11!",
                "حاول تجاوز زحلقتي الحادة أيها الرقم \u206611\u2069!",
                "南葛の11番、俺のカミソリタックルをかわしてみせろ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "misaki", StoryPortraitExpression::smiling, {
                "We broke past Soda's flank and marched cleanly into the semifinals!",
                "تجاوزنا جناح سودا وعبرنا بثبات إلى نصف النهائي!",
                "早田のサイドを突破して準決勝進出だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "misaki", StoryPortraitExpression::exhausted, {
                "Soda never gave up a single yard... What an intense 1-goal quarterfinal.",
                "لم يتنازل سودا عن شبر واحد... يا له من ربع نهائي مشتعل بفارق هدف.",
                "早田くんの執念は凄かった……ぎりぎりの1点差勝負だったな。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "morisaki", StoryPortraitExpression::determined, {
                "I won't let Soda's Razor curve fool me twice. Let us run it back!",
                "لن أسمح لانحناء تسديدة سودا بخداعي مرتين. هيا للإعادة!",
                "二度と同じコースは抜かせない！もう一試合、全力で挑もう！"
            }}
        }}
    },
    {
        10u, CampaignStoryArc::japan_youth,
        {"Stage 10: Field Prince Duel", "المرحلة \u206610\u2069: مواجهة أمير الملاعب", "第10戦・フィールドの貴公子"},
        {"Musashi High", "ثانوية موساشي", "武蔵高校"},
        "misugi",
        {"misugi_offside_elegance", "offside_trap", "misugi", StoryPortraitExpression::determined, {
            "Misugi springs Musashi's Offside Trap!", "ميسوغي يفعّل مصيدة التسلل لموساشي!", "三杉の精密なオフサイドトラップ！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "misaki", StoryPortraitExpression::neutral, {
                "Facing Jun Misugi is always a tactical chess match. Respect his offside trap.",
                "مواجهة جون ميسوغي دائماً معركة تكتيكية خالصة. احذروا مصيدة التسلل.",
                "三杉くんとの試合はいつも頭脳戦だ。オフサイドトラップに気をつけよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "misugi", StoryPortraitExpression::determined, {
                "Nankatsu took the lead, yet Musashi won't bow easily. Watch my second-half surge!",
                "تقدمت نانكاتسو، لكن موساشي لن تستسلم بسهولة. ترقبوا اندفاعنا!",
                "南葛に先手を許したが、武蔵はまだ終わらない。後半を見ろ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "misugi", StoryPortraitExpression::exhausted, {
                "My stamina is fading, but as captain I won't leave this pitch with regrets!",
                "لياقتي تتراجع، لكنني بصفتي قائداً لن أغادر هذا الملعب بندم!",
                "体力の限界が近い……でも、キャプテンとして悔いは残せない！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "misaki", StoryPortraitExpression::shocked, {
                "Misugi's playmaking has us trailing! Beat his trap with late runs from deep!",
                "تنظيم ميسوغي وضعنا في الخلف! اكسروا مصيدته بانطلاقات من الخلف!",
                "三杉くんのゲームメイクに押されている！二列目から飛び出そう！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "misugi", StoryPortraitExpression::determined, {
                "Show me Nankatsu's best play, Misaki—I am giving everything I have!",
                "أرني أفضل ما لدى نانكاتسو يا ميساكي، فأنا أبذل كل ما أملك!",
                "南葛の全力を見せてくれ、岬くん！俺も全力で応える！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "misaki", StoryPortraitExpression::smiling, {
                "Thank you for an unforgettable match, Misugi. Let us fight together for Japan soon!",
                "شكراً على مباراة لا تُنسى يا ميسوغي. سنقاتل معاً لأجل اليابان قريباً!",
                "素晴らしい試合をありがとう、三杉くん。次は同じ日本代表で戦おう！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "misugi", StoryPortraitExpression::smiling, {
                "A thrilling 1-goal duel, Misaki. Take Nankatsu all the way to the final!",
                "مباراة مثيرة بفارق هدف واحد يا ميساكي. قد نانكاتسو إلى النهائي!",
                "見事な1点差の勝負だったよ、岬くん。このまま決勝まで駆け上がれ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "misaki", StoryPortraitExpression::exhausted, {
                "Musashi's genius outmaneuvered us today. We must solve his trap next time!",
                "تفوق علينا دهاء موساشي اليوم. علينا حل لغز مصيدته في المرة القادمة!",
                "三杉くんの戦術に敗れたか……次は必ずあのトラップを攻略しよう！"
            }}
        }}
    },
    {
        11u, CampaignStoryArc::japan_youth,
        {"Stage 11: Northern Avalanche", "المرحلة \u206611\u2069: الانهيار الشمالي", "第11戦・雪国からの挑戦"},
        {"Furano High", "ثانوية فورانو", "ふらの高校"},
        "matsuyama",
        {"matsuyama_eagle_shot", "eagle_shot", "matsuyama", StoryPortraitExpression::determined, {
            "Matsuyama fires the long Eagle Shot!", "ماتسوياما يطلق تسديدة النسر البعيدة!", "松山のロング・イーグルショット！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "ishizaki", StoryPortraitExpression::determined, {
                "Semifinal against Matsuyama and Furano! Beware their synchronized Avalanche Attack!",
                "نصف النهائي أمام ماتسوياما وفورانو! احذروا هجومهم الجماعي المتلاحق!",
                "準決勝は松山率いるふらの高校！怒涛の雪崩攻撃に負けるな！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "matsuyama", StoryPortraitExpression::determined, {
                "We are down, Furano, but our spirit never freezes! Rally together in the second half!",
                "نحن متأخرون يا فورانو، لكن عزيمتنا لا تنكسر! لننتفض في الشوط الثاني!",
                "リードされてもふらのの闘志は消えない！後半こそ逆転するぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "matsuyama", StoryPortraitExpression::shouting, {
                "No one beats Furano in grit and teamwork! Keep pressing forward!",
                "لا أحد يتفوق على فورانو في العزيمة والعمل الجماعي! واصلوا التقدم!",
                "粘りとチームワークならふらのが一番だ！後半も攻め続けるぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "misaki", StoryPortraitExpression::exhausted, {
                "Furano's avalanche wave has us pinned back! Win the loose balls and counter!",
                "موجات فورانو تحاصرنا في منطقتنا! قاتلوا على الكرات المشتركة وارتدوا!",
                "ふらのの雪崩攻撃に押し込まれている！ルーズボールを拾って反撃だ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "matsuyama", StoryPortraitExpression::determined, {
                "Take this—my Eagle Shot fired from deep midfield!",
                "استعدوا لهذه — تسديدة النسر من عمق وسط الملعب!",
                "受けてみろ！中盤からのイーグルショットだ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "misaki", StoryPortraitExpression::smiling, {
                "Furano pushed us to our limit. Now only Toho stands in the final!",
                "دفعتنا فورانو إلى أقصى حدودنا. الآن لم يبق سوى توهو في النهائي!",
                "ふらのの団結力は凄かった。さあ、残るは決勝の東邦学園だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "matsuyama", StoryPortraitExpression::neutral, {
                "So close... Beat Hyuga in the final for all of us, Misaki!",
                "كنا قريبين جداً... اهزموا هيوغا في النهائي من أجلنا جميعاً يا ميساكي!",
                "あと一歩だった……岬、俺たちの分まで決勝で日向を倒してこい！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "ishizaki", StoryPortraitExpression::exhausted, {
                "Furano's stamina wore us down. Catch our breath and reach that final!",
                "استنزفتنا لياقة فورانو. لنستعد ونقاتل مجدداً لبلوغ النهائي!",
                "ふらのの粘りに負けた……まだ終わらない、決勝への切符を掴み直すぞ！"
            }}
        }}
    },
    {
        12u, CampaignStoryArc::japan_youth,
        {"Stage 12: High School Final", "المرحلة \u206612\u2069: نهائي بطولة المدارس", "第12戦・全国大会決勝"},
        {"Toho Academy", "أكاديمية توهو", "東邦学園"},
        "hyuga",
        {"hyuga_neo_tiger_shot", "neo_tiger_shot", "hyuga", StoryPortraitExpression::shouting, {
            "Hyuga unleashes the Neo Tiger Shot!", "هيوغا يطلق تسديدة النمر المطورة!", "日向のネオタイガーショット炸裂！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "hyuga", StoryPortraitExpression::shouting, {
                "This time Toho takes the High School crown cleanly! Come at me, Nankatsu!",
                "هذه المرة ستحسم توهو اللقب لصالحها بجدارة! تقدموا يا لاعبي نانكاتسو!",
                "今度こそ東邦が単独優勝を掴み取る！かかってこい、南葛！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "hyuga", StoryPortraitExpression::shouting, {
                "Impossible—we are trailing Nankatsu?! Push harder, Wakashimazu and Sawada!",
                "مستحيل، هل نحن متأخرون أمام نانكاتسو؟! اندفعوا بقوة أكبر!",
                "馬鹿な、南葛にリードされてるだと！？若島津、沢田、もっと攻めるぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "misaki", StoryPortraitExpression::exhausted, {
                "Wakashimazu guards the net and Hyuga's Tiger Shot shakes the goalposts...",
                "واكاشيمازو يحرس المرمى وتسديدة النمر لهيوغا تهز القائمين...",
                "若島津くんの守りと日向くんのタイガーショット……まさに死闘だ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "ishizaki", StoryPortraitExpression::shocked, {
                "Toho leads the final! Stand tall, Nankatsu—we never quit before the whistle!",
                "تتقدم توهو في النهائي! اصمدوا يا نانكاتسو، لن نستسلم قبل الصافرة!",
                "東邦にリードされた！でも南葛は最後の笛まで絶対に諦めないぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "hyuga", StoryPortraitExpression::determined, {
                "Tear through the net! Neo Tiger Shot!!",
                "مزقي الشباك! تسديدة النمر المطورة!!",
                "ゴールを突き破れ！ネオタイガーショット！！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "hyuga", StoryPortraitExpression::neutral, {
                "Great match, Nankatsu. Wait for us on the world stage, Tsubasa!",
                "مباراة عظيمة يا نانكاتسو. انتظرنا على الساحة العالمية يا تسوباسا!",
                "いい勝負だったな、南葛。翼、世界の舞台で待っていろ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "misaki", StoryPortraitExpression::smiling, {
                "We won the High School Championship by a single goal! Tsubasa, we kept our promise!",
                "حققنا بطولة المدارس بفارق هدف واحد! لقد وفينا بوعدنا يا تسوباسا!",
                "1点差で全国優勝だ！翼くん、約束は果たしたよ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "misaki", StoryPortraitExpression::exhausted, {
                "Hyuga's Tiger Shot took the crown... Nankatsu won't bow out like this—rematch!",
                "حسمت تسديدة النمر اللقب... لن نستسلم هكذا، هيا لإعادة النهائي!",
                "日向くんの執念に屈したか……このままじゃ終われない、再戦だ！"
            }}
        }}
    },
    {
        13u, CampaignStoryArc::japan_youth,
        {"Stage 13: Japan Cup — Italian Shield", "المرحلة \u206613\u2069: كأس اليابان — الدرع الإيطالي", "第13戦・ジャパンカップ開幕"},
        {"AS Roma", "نادي روما", "ASローマ"},
        "ramcane",
        {"ramcane_catenaccio", "zone_press", "ramcane", StoryPortraitExpression::shouting, {
            "Ramcane seals AS Roma's defense!", "رامكاني يغلق دفاع روما بإحكام!", "ラムカーネが鉄壁の守りを敷く！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "roberto", StoryPortraitExpression::determined, {
                "São Paulo enters the Japan Cup! First up is Italy's tactical club AS Roma.",
                "يبدأ ساو باولو مشواره في كأس اليابان أمام نادي روما الإيطالي المنظم!",
                "ジャパンカップ開幕！サンパウロの初戦はイタリアの戦術派ASローマだ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "roberto", StoryPortraitExpression::smiling, {
                "We broke Roma's zone early! Keep stretching their backline wide.",
                "كسرنا دفاع روما مبكراً! واصلوا توسيع خطهم الخلفي عبر الأطراف.",
                "ローマのゾーンを早くも攻略したな！このままサイドへ揺さぶれ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::neutral, {
                "Roma's zone defense closes fast. Quick switches will pull them apart.",
                "دفاع المنطقة لدى روما ينغلق سريعاً. نحتاج إلى تمريرات عرضية لفتح الثغرات.",
                "ローマのゾーンディフェンスは隙がない。素早いサイドチェンジで揺さぶろう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::determined, {
                "Roma scored and dropped into a low block. Time for the Cyclone / Drive Shot!",
                "سجل روما وتراجع للدفاع. حان وقت اختراقهم بالتسديدات القوية!",
                "ローマに先制されて守りを固められた！ドライブシュートでこじ開けるぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "ramcane", StoryPortraitExpression::shouting, {
                "Italian tactical discipline will lock your Brazilian rhythm down!",
                "الانضباط التكتيكي الإيطالي سيوقف إيقاعكم البرازيلي تماماً!",
                "イタリアの戦術眼で、サンパウロのリズムを完全に封じてみせる！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "A clean victory back on Japanese soil! It feels great to play here again.",
                "انتصار رائع على أرض اليابان! كم يسعدني اللعب هنا مجدداً.",
                "日本のピッチでの勝利は格別だ！さあ、次へ進もう！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "roberto", StoryPortraitExpression::neutral, {
                "Breaking Italian tactics by 1 goal shows real patience. Well played, São Paulo.",
                "كسر التكتيك الإيطالي بفارق هدف يظهر صبراً حقيقياً. أحسنتم.",
                "1点差でもイタリアの堅守を破ったのは見事だ。次も集中していけ。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "roberto", StoryPortraitExpression::shocked, {
                "Roma's catenaccio frustrated every attack. Adjust our spacing and retry!",
                "أحبط دفاع روما كل هجماتنا. لنعدّل تمركزنا ونعيد المحاولة!",
                "ローマの守備網に封じられたな……攻撃の組み立てを練り直そう！"
            }}
        }}
    },
    {
        14u, CampaignStoryArc::japan_youth,
        {"Stage 14: Japan Cup — Panther Speed", "المرحلة \u206614\u2069: كأس اليابان — سرعة النمر", "第14戦・黒豹の疾走"},
        {"Club Uruguay", "نادي أوروغواي", "クラブ・ウルグアイ"},
        "victorino",
        {"victorino_panther_dash", "panther_dash", "victorino", StoryPortraitExpression::shouting, {
            "Victorino ignites the Panther Dash!", "فيكتورينو ينطلق بسرعة النمر الأسود!", "ビクトリーノの黒豹ダッシュ発動！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "Ramon Victorino's breakaway speed can turn any turnover into a goal!",
                "انطلاقة رامون فيكتورينو السريعة تحول أي خطأ إلى هدف محقق!",
                "ビクトリーノの俊足は一瞬の隙も許さない。気を引き締めていこう！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "roberto", StoryPortraitExpression::smiling, {
                "We kept Victorino boxed in and built a lead! Don't give him open grass behind.",
                "حاصرنا فيكتورينو وتقدمنا! لا تتركوا له مساحات خالية في الخلف.",
                "ビクトリーノをよく抑えてリードしたな！裏のスペースだけは空けるなよ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "roberto", StoryPortraitExpression::shocked, {
                "He outran two markers in seconds! Keep a sweeper deep behind our line!",
                "تجاوز مدافعين في ثوانٍ! أبقوا مدافعاً متأخراً لحماية العمق!",
                "一瞬で二人のマークを置き去りにした！最終ラインのカバーを厚くしろ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::exhausted, {
                "Victorino's counterattack put us down! Tighten midfield passes and strike back!",
                "وضعتنا مرتدة فيكتورينو في الخلف! أتقنوا التمريرات لنرد بقوة!",
                "ビクトリーノの速攻に先手を取られた！パスミスを減らして反撃だ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "victorino", StoryPortraitExpression::shouting, {
                "Catch the South American Panther if you can!",
                "الحقوا بنمر أمريكا الجنوبية إن استطعتم!",
                "南米の黒豹のスピードに追いつけるかな！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "We outpaced Club Uruguay with crisp teamwork! Next comes an old rival!",
                "تفوقنا على نادي أوروغواي باللعب الجماعي! المواجهة القادمة أمام منافس قديم!",
                "見事な連携でウルグアイを抑え込んだ！次はいよいよあの男が待つ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::exhausted, {
                "Every sprint against Victorino takes everything out of you... What speed!",
                "كل سباق مع فيكتورينو يستهلك كل طاقتك... يا لها من سرعة!",
                "ビクトリーノとの走り合いは本当にキツい……凄いスピードだった！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::determined, {
                "Victorino's speed burned us today. Tighter marking next match—let us go again!",
                "تفوقت علينا سرعة فيكتورينو اليوم. سنراقبه بإحكام أكبر في الإعادة!",
                "黒豹のスピードを止められなかった……守備を固めてリベンジだ！"
            }}
        }}
    },
    {
        15u, CampaignStoryArc::japan_youth,
        {"Stage 15: Japan Cup — SGGK Reunion", "المرحلة \u206615\u2069: كأس اليابان — لقاء الحارس الأسطوري", "第15戦・SGGKとの再会"},
        {"Hamburger SV", "نادي هامبورغ", "ハンブルガーSV"},
        "wakabayashi",
        {"wakabayashi_sggk_catch", "sggk_catch", "wakabayashi", StoryPortraitExpression::shouting, {
            "Wakabayashi locks the box as SGGK!", "واكاباياشي يحصّن المرمى ببراعة الحارس الخارق!", "若林がSGGKの鉄壁セーブを見せる！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "wakabayashi", StoryPortraitExpression::determined, {
                "Welcome back to Japan, Tsubasa. Let us see if your shot can beat Germany's #1 keeper!",
                "أهلاً بعودتك إلى اليابان يا تسوباسا. لنرَ إن كانت تسديدتك تهزم الحارس رقم \u20661\u2069 في ألمانيا!",
                "おかえり、翼。ドイツで鍛えた俺の守りを破れるか試してみろ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "wakabayashi", StoryPortraitExpression::shocked, {
                "You scored past me already?! Don't get cocky—I won't concede a second half goal!",
                "سجلت في مرماي بالفعل؟! لا تغتر، لن أسمح بأي هدف في الشوط الثاني!",
                "俺から点を奪ったか！だが後半は1本たりともゴールを許さねえぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::smiling, {
                "Genzo hasn't lost an ounce of sharpness! It feels thrilling to test him again.",
                "لم يفقد غينزو ذرة من براعته! مواجهته مجدداً تمنحني حماساً هائلاً.",
                "源三くんの反応は相変わらず凄いな！戦っていてワクワクするよ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::determined, {
                "Hamburger SV leads and Genzo saves everything outside the box... Break into the area!",
                "يتقدم هامبورغ وغينزو يصد كل شيء من بعيد... علينا الاختراق داخل المنطقة!",
                "ハンブルガーにリードされた！ペナルティエリアの中まで切り込んで撃つぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "wakabayashi", StoryPortraitExpression::shouting, {
                "Outside the penalty box, no shot gets past Genzo Wakabayashi!",
                "من خارج منطقة الجزاء، لا تسديدة تعبر غينزو واكاباياشي!",
                "ペナルティエリアの外からのシュートは、この若林源三が全部止める！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "wakabayashi", StoryPortraitExpression::smiling, {
                "You never stop evolving, Tsubasa. Next time we stand on the same pitch as teammates!",
                "أنت لا تتوقف عن التطور يا تسوباسا. في المرة القادمة سنلعب في فريق واحد!",
                "相変わらず成長が早いな、翼。次は同じ日本代表のゴールを守ろうぜ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::smiling, {
                "Beating Genzo by even one goal took my very best shot! What a keeper!",
                "تسجيل هدف الفوز في مرمى غينزو تطلّب أفضل تسديدة لدي! يا له من حارس!",
                "源三くんから1点奪うのも本当に大変だった！やっぱり凄いキーパーだ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "wakabayashi", StoryPortraitExpression::determined, {
                "Not good enough yet, Tsubasa! Come back at me with everything you have!",
                "لم يكن ذلك كافياً بعد يا تسوباسا! عد إليّ بكل ما تملك من قوة!",
                "まだ俺の壁は越えられねえぞ、翼！全力で何度でも挑んでこい！"
            }}
        }}
    },

    // -----------------------------------------------------------------------
    // Act 3: World Youth - Japan Cup Finale, Qualifiers & World Finals (16..34)
    // -----------------------------------------------------------------------
    {
        16u, CampaignStoryArc::world_youth,
        {"Stage 16: World Youth Prelude", "المرحلة \u206616\u2069: تمهيد شباب العالم", "第16戦・全日本ユースとの激突"},
        {"All-Japan Youth", "منتخب شباب اليابان", "全日本ユース"},
        "hyuga",
        {"japan_golden_trio", "golden_duo_neo_tiger", "hyuga", StoryPortraitExpression::shouting, {
            "All-Japan's Golden Trio & Tiger clash!", "تألق الثلاثي الذهبي ونمر اليابان!", "全日本ユースの猛攻が押し寄せる！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "Before we unite for the World Youth Cup, São Paulo faces All-Japan Youth at full power!",
                "قبل أن نتحد لكأس شباب العالم، يواجه ساو باولو منتخب شباب اليابان بكامل قوته!",
                "ワールドユースへ挑む前に、サンパウロとして全日本ユースの力を確かめる！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "tsubasa", StoryPortraitExpression::smiling, {
                "Everyone in Japan has grown so strong—yet São Paulo still holds the edge!",
                "تطور الجميع في اليابان كثيراً — ومع ذلك ما زال التفوق لساو باولو!",
                "みんな驚くほど成長している……それでもサンパウロの意地を見せるよ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "misugi", StoryPortraitExpression::neutral, {
                "Japan's Golden Generation has grown sharper than ever. Every duel matters.",
                "جيل اليابان الذهبي أصبح أكثر حدة من أي وقت مضى. كل التحام حاسم.",
                "全日本メンバーの連携が確実に進化している。後半も見応えがあるぞ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::shocked, {
                "All-Japan Youth took the lead on us?! Hyuga and Misaki aren't holding back!",
                "تقدم علينا منتخب شباب اليابان؟! هيوغا وميساكي يلعبان بكل قوة!",
                "全日本ユースにリードされた！？日向くんも岬くんも本気だ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "hyuga", StoryPortraitExpression::shouting, {
                "Show me Brazil's best, Tsubasa! My Neo Tiger Shot won't lose to you!",
                "أرني أفضل ما تعلمته في البرازيل يا تسوباسا! تسديدتي لن تخسر أمامك!",
                "ブラジル仕込みの技を見せてみろ、翼！俺のタイガーは負けねえ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "Now we are united as All-Japan Youth! Let us conquer the World Youth Cup together!",
                "الآن اتحدنا في منتخب شباب اليابان! لننطلق معاً نحو لقب كأس شباب العالم!",
                "これで全員が揃った！さあ、全日本ユースで世界一を掴みに行くぞ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "hyuga", StoryPortraitExpression::determined, {
                "One goal apart—just wait until we combine our shots against the world!",
                "هدف واحد فقط فصلنا — انتظروا حتى نوحد تسديداتنا أمام منتخبات العالم!",
                "1点差の勝負だったな……だが俺たちが組めば世界にも負けない！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::determined, {
                "Japan's teamwork beat São Paulo today! One more test before I put on the Japan jersey!",
                "تفوق عمل اليابان الجماعي اليوم! اختبار آخر قبل أن أرتدي قميص المنتخب!",
                "全日本の力に押されたか……代表に合流する前にもう一度勝負だ！"
            }}
        }}
    },
    {
        17u, CampaignStoryArc::world_youth,
        {"Stage 17: Asian Qualifier #1", "المرحلة \u206617\u2069: التصفيات الآسيوية \u20661\u2069", "第17戦・アジア予選初戦"},
        {"Syria Youth", "شباب سوريا", "シリアユース"},
        "syria_captain",
        {"syria_crescent_press", "crescent_press", "syria_captain", StoryPortraitExpression::shouting, {
            "Syria launches a fierce wing press!", "سوريا تشن ضغطاً شرساً على الأطراف!", "シリアの激しいプレッシング！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "coach_mikami", StoryPortraitExpression::neutral, {
                "Asian Qualifiers begin today. Respect every opponent and dictate play from minute 1.",
                "تبدأ التصفيات الآسيوية اليوم. احترموا كل خصم وافرضوا إيقاعكم منذ الدقيقة \u20661\u2069.",
                "今日からアジア予選が始まる。油断せず1分から自分たちのサッカーを貫け。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "coach_mikami", StoryPortraitExpression::smiling, {
                "Good opening half. Keep moving the ball cleanly and avoid needless fouls.",
                "شوط أول جيد. واصلوا تدوير الكرة بنظافة وتجنبوا الأخطاء المجانية.",
                "いい前半だった。このまま正確なパスでゲームをコントロールしろ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::determined, {
                "Keep circulating the ball quickly to open lanes through their compact midfield.",
                "واصلوا تدوير الكرة بسرعة لفتح الممرات وسط تكتلهم الدفاعي.",
                "相手の中盤はコンパクトだ。速いパス回しでスペースを作っていこう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "coach_mikami", StoryPortraitExpression::shouting, {
                "Wake up! You are trailing in the qualifier opener—reclaim the midfield now!",
                "استيقظوا! أنتم متأخرون في افتتاح التصفيات — استعيدوا وسط الملعب الآن!",
                "目を覚ませ！予選初戦で遅れを取ったまま終わるな、中盤を取り返せ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "syria_captain", StoryPortraitExpression::shouting, {
                "We will not hand Japan an easy opening victory!",
                "لن نمنح اليابان فوزاً سهلاً في المباراة الافتتاحية!",
                "日本に簡単な勝利は渡さない！全力で食い下がってみせる！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "hyuga", StoryPortraitExpression::smiling, {
                "Solid first win in Asia! Keep that scoring edge sharp.",
                "بداية قوية في آسيا! لنحافظ على هذه الحدة التهديفية.",
                "アジア予選の好スタートだ！この調子で点を奪い続けるぞ。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "coach_mikami", StoryPortraitExpression::neutral, {
                "Three points earned, though a 1-goal margin shows Asia will not roll over.",
                "حصدنا النقاط الثلاث، لكن الفوز بفارق هدف يؤكد صعوبة التصفيات الآسيوية.",
                "勝ち点を得たが、1点差の勝利だ。アジア予選に楽な試合などないぞ。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::exhausted, {
                "A shock defeat in opener #1! We must bounce back immediately to stay alive!",
                "خسارة مفاجئة في الافتتاح! يجب أن نعود للفوز فوراً لنبقى في السباق!",
                "初戦を落とすなんて……このまま終われない、必ず立て直して勝つ！"
            }}
        }}
    },
    {
        18u, CampaignStoryArc::world_youth,
        {"Stage 18: Asian Qualifier #2", "المرحلة \u206618\u2069: التصفيات الآسيوية \u20662\u2069", "第18戦・アジア予選第2戦"},
        {"China Youth", "شباب الصين", "中国ユース"},
        "ri_haisen",
        {"china_dragon_counter", "dragon_counter", "ri_haisen", StoryPortraitExpression::determined, {
            "Ri Haisen sparks China's counterattack!", "لي هايسن يقود هجمة الصين المرتدة!", "李拝線の鋭いカウンター攻撃！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "matsuyama", StoryPortraitExpression::determined, {
                "China Youth plays disciplined counter-football. Stay compact when we lose possession.",
                "يلعب منتخب شباب الصين بهجمات مرتدة منظمة. حافظوا على التماسك عند فقدان الكرة.",
                "中国ユースは統制の取れた速攻が持ち味だ。攻守の切り替えを徹底しよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "misaki", StoryPortraitExpression::smiling, {
                "Our triangle passing has their defense chasing shadows. Stay alert on breaks!",
                "تمريراتنا المثلثة أربكت دفاعهم. حافظوا فقط على اليقظة أمام المرتدات!",
                "トライアングルパスが綺麗に決まっているな。カウンターだけ警戒しよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "misaki", StoryPortraitExpression::neutral, {
                "Quick triangle passes between Tsubasa, Hyuga, and me will crack their line.",
                "التمريرات المثلثة السريعة بيني وبين تسوباسا وهيوغا ستفكك خطهم الخلفي.",
                "翼くんと日向くん、俺のトライアングルパスで守備網を崩せるはずだ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "matsuyama", StoryPortraitExpression::shouting, {
                "China caught us on the break! Track back faster and win the second balls!",
                "باغتتنا الصين بهجمة مرتدة! ارتدوا أسرع وقاتلوا على الكرة الثانية!",
                "中国のカウンターにやられた！戻りを速くしてセカンドボールを奪うぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "ri_haisen", StoryPortraitExpression::determined, {
                "Japan's Golden Trio—let us see how you handle our coordinated press!",
                "الثلاثي الذهبي لليابان — لنرَ كيف تتعاملون مع ضغطنا المنظم!",
                "日本のゴールデントリオ、俺たちの連携プレスを突破できるか！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "Great team rhythm! Two wins from two in the Asian Qualifiers.",
                "إيقاع جماعي ممتاز! انتصاران متتاليان في التصفيات الآسيوية.",
                "いいリズムで勝てたな！アジア予選2連勝だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "matsuyama", StoryPortraitExpression::determined, {
                "Tight 1-goal win against a disciplined squad. Our transition defense saved us.",
                "فوز صعب بفارق هدف أمام فريق منظم. دفاع التحولات أنقذنا اليوم.",
                "統制の取れた相手によく1点差で勝ち切ったな。次に繋がる勝利だ。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "misaki", StoryPortraitExpression::exhausted, {
                "China's counterattacks sealed us off. Time to sharpen our Golden Trio timing!",
                "أغلقت مرتدات الصين طريقنا. لنضبط توقيت الثلاثي الذهبي في الإعادة!",
                "相手の速攻を止められなかった……もう一度連携を高めて挑戦だ！"
            }}
        }}
    },
    {
        19u, CampaignStoryArc::world_youth,
        {"Stage 19: Asian Qualifier #3", "المرحلة \u206619\u2069: التصفيات الآسيوية \u20663\u2069", "第19戦・アジア予選第3戦"},
        {"Iran Youth", "شباب إيران", "イランユース"},
        "iran_ace",
        {"iran_aerial_power", "power_header", "iran_ace", StoryPortraitExpression::shouting, {
            "Iran dominates the box with height!", "إيران تفرض تفوقها الجوي داخل المنطقة!", "イランの圧倒的な空中戦が迫る！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "hyuga", StoryPortraitExpression::determined, {
                "Iran brings sheer physical strength and aerial dominance. We won't back down!",
                "يمتاز منتخب إيران بالقوة البدنية والكرات الهوائية. لن نتراجع خطوة!",
                "イランはフィジカルと高さが強みだ。当たり負けする気はねえぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "jito", StoryPortraitExpression::smiling, {
                "Ha! We matched their muscle and took the lead! Keep winning those headers!",
                "ها! جاريناهم في القوة البدنية وتقدمنا! واصلوا حسم الكرات الهوائية!",
                "ははっ、パワー勝負でも負けてねえぞ！後半も競り勝つたい！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "jito", StoryPortraitExpression::shouting, {
                "Leave the aerial clearances to me! Push forward on every second ball!",
                "اتركوا الكرات الهوائية لي! اندفعوا للأمام على كل كرة مرتدة!",
                "空中戦の競り合いは俺に任せろ！セカンドボールを拾って攻めるぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "hyuga", StoryPortraitExpression::shouting, {
                "Their height got a header past us! Play low, fast ground passes in the second half!",
                "تفوقوا علينا برأسية! العبوا تمريرات أرضية سريعة ومنخفضة في الشوط الثاني!",
                "高さで先制された！後半は低い弾道の速いパスで翻弄するぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "iran_ace", StoryPortraitExpression::shouting, {
                "Our power headers will overwhelm your defense in the box!",
                "ضرباتنا الرأسية القوية ستهز شباككم داخل المنطقة!",
                "このパワーと高さで日本の守りを押し潰す！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "jito", StoryPortraitExpression::smiling, {
                "Physical battles are my specialty! Clean win over Iran!",
                "المواجهات البدنية تخصصي! فوز نظيف ومستحق على إيران!",
                "肉弾戦なら俺の得意分野だぜ！イラン相手に完勝だな！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::exhausted, {
                "A rugged physical battle from kickoff to whistle, but Japan edged it!",
                "معركة بدنية شاقة من البداية حتى الصافرة، لكن اليابان حسمتها!",
                "最後まで激しい当たりだった……でも、よく競り勝った！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "hyuga", StoryPortraitExpression::determined, {
                "We let them bully us in the air. Next match, we strike back twice as hard!",
                "سمحنا لهم بالتفوق في الهواء. في المرة القادمة سنرد بقوة مضاعفة!",
                "空中戦で競り負けたか……次は倍のパワーでぶつかってやる！"
            }}
        }}
    },
    {
        20u, CampaignStoryArc::world_youth,
        {"Stage 20: Asian Qualifier #4", "المرحلة \u206620\u2069: التصفيات الآسيوية \u20664\u2069", "第20戦・アジア予選第4戦"},
        {"North Korea Youth", "شباب كوريا الشمالية", "北朝鮮ユース"},
        "north_korea_ace",
        {"dprk_iron_press", "iron_press", "north_korea_ace", StoryPortraitExpression::determined, {
            "Relentless midfield press closes in!", "ضغط متواصل يغلق وسط الملعب!", "休まないチェイシングが包囲する！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "misugi", StoryPortraitExpression::neutral, {
                "North Korea presses tirelessly for all 90 minutes. Keep passes crisp and early.",
                "يضغط الخصم بلا كلل طوال \u206690\u2069 دقيقة. حافظوا على سرعة التمرير المبكر.",
                "北朝鮮は90分間休まずプレスをかけてくる。判断を速くしよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "misugi", StoryPortraitExpression::smiling, {
                "Early passing broke their press cleanly! Maintain possession and tire them out.",
                "التمرير المبكر كسر ضغطهم بنجاح! حافظوا على الاستحواذ واستنزفوهم.",
                "速いパス回しでプレスを無力化できた！このまま主導権を握ろう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::determined, {
                "Release the ball one beat faster so their double-teams arrive too late.",
                "مرروا الكرة أسرع بنبضة واحدة كي تتأخر رقابة الخصم المزدوجة.",
                "ワンテンポ速く球を離せば、相手の二人目の寄せが間に合わないはずだ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::exhausted, {
                "Their press forced a turnover! Don't dribble into traps—use wide outlets!",
                "أجبرنا ضغطهم على خطأ! لا تراوغوا وسط الحصار ومرروا نحو الأطراف!",
                "プレスに引っかかって先制された！無理に持たずサイドへ展開しよう！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "north_korea_ace", StoryPortraitExpression::determined, {
                "We will not concede an inch of the midfield!",
                "لن نتنازل عن شبر واحد في وسط الملعب!",
                "中盤の主導権は一歩も譲らない！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "misaki", StoryPortraitExpression::smiling, {
                "Clean passing unlocked the entire pitch. Onto the Gulf showdown!",
                "التمرير المتقن فتح المساحات في كامل الملعب. نحو المواجهة القادمة!",
                "正確なパスワークが効いたな。次はいよいよ終盤戦だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "misugi", StoryPortraitExpression::neutral, {
                "They pressed until the 90th minute, yet one sharp combination sealed the win.",
                "ضغطوا حتى الدقيقة \u206690\u2069، لكن جملة تكتيكية واحدة حسمت الفوز.",
                "90分まで激しいプレスだったが、ワンチャンスをモノにできたな。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "misugi", StoryPortraitExpression::shocked, {
                "Too many turnovers under their press... We must move the ball faster next time.",
                "فقدنا الكرة كثيراً تحت ضغطهم... علينا تسريع التمرير في الإعادة.",
                "プレスに判断を狂わされたな……次はもっと素早く球を動かそう。"
            }}
        }}
    },
    {
        21u, CampaignStoryArc::world_youth,
        {"Stage 21: Asian Qualifier #5", "المرحلة \u206621\u2069: التصفيات الآسيوية \u20665\u2069", "第21戦・アジア予選第5戦"},
        {"Saudi Arabia Youth", "شباب السعودية", "サウジアラビアユース"},
        "saudi_ace",
        {"saudi_desert_flash", "desert_flash", "saudi_ace", StoryPortraitExpression::shouting, {
            "Saudi's Desert Flash burns down the wing!", "ومضة الصحراء تنطلق بسرعة خاطفة على الجناح!", "サウジの俊足ウイングが切り裂く！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "Saudi Arabia's skillful forwards can break open any gap with sudden pace!",
                "مهاجمو السعودية المهاريون قادرون على استغلال أي ثغرة بسرعة خاطفة!",
                "サウジアラビアの鋭い個人技とスピードには要注意だ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "wakashimazu", StoryPortraitExpression::smiling, {
                "Our backline read their feints well! Keep closing the near post on wing drives.",
                "قرأ دفاعنا مراوغاتهم ببراعة! واصلوا إغلاق الزاوية القريبة.",
                "相手のフェイントをよく止めているぞ！このままリードを守り切ろう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "wakashimazu", StoryPortraitExpression::shocked, {
                "Their wing bursts catch defenders off-balance—stay tight on the far post!",
                "انطلاقاتهم على الأطراف تربك الدفاع — راقبوا القائم البعيد بإحكام!",
                "サイドからの切り込みが速い！ファーサイドのケアを忘れるな！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::determined, {
                "Saudi's pace has us trailing! Match their speed with rapid vertical passes!",
                "سرعتهم وضعتنا في الخلف! لنرد بتمريرات عمودية خاطفة!",
                "スピードに振り切られた！俺たちも縦への速い攻めで追いつくぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "saudi_ace", StoryPortraitExpression::shouting, {
                "Watch our wing speed slice right through Japan's backline!",
                "شاهدوا سرعة أجنحتنا وهي تخترق دفاع اليابان!",
                "俺たちのスピードとテクニックで日本の守備を切り裂く！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "One match left in Asia! South Korea awaits us for the top seed!",
                "بقيت مباراة واحدة في آسيا! كوريا الجنوبية تنتظرنا على الصدارة!",
                "アジア予選も残すところあと一戦！韓国戦に勝って世界へ行くぞ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "wakashimazu", StoryPortraitExpression::exhausted, {
                "That 1-goal win took every ounce of reflex! South Korea will be even tougher.",
                "تطلب هذا الفوز بفارق هدف كل ردة فعل لدي! كوريا الجنوبية ستكون أصعب.",
                "ギリギリの1点差だったぜ……次の韓国戦はさらに気合を入れるぞ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "wakashimazu", StoryPortraitExpression::determined, {
                "They slipped behind our wingback once too often. Reset and shut that flank down!",
                "تسللوا خلف ظهيرنا أكثر من اللازم. لنعد ونغلق ذلك الجناح تماماً!",
                "サイドを崩されたのが痛かったな……次こそ俺がゴールを死守する！"
            }}
        }}
    },
    {
        22u, CampaignStoryArc::world_youth,
        {"Stage 22: Asian Qualifier Final", "المرحلة \u206622\u2069: نهائي تصفيات آسيا", "第22戦・アジア予選決勝"},
        {"South Korea Youth", "شباب كوريا الجنوبية", "韓国ユース"},
        "sha_shungun",
        {"korea_twin_volley", "twin_volley", "sha_shungun", StoryPortraitExpression::shouting, {
            "Cha & Lee unleash Twin Striker Volley!", "تشا ولي يطلقان تسديدة الثنائي الصاروخية!", "韓国ツートップの必殺ボレー発動！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "hyuga", StoryPortraitExpression::determined, {
                "South Korea's twin aces stand between us and the World Youth Cup! Full throttle!",
                "ثنائي كوريا الجنوبية يقف بيننا وبين كأس العالم للشباب! بكل قوتنا!",
                "韓国のツートップを倒して世界大会へ行く！最初から全開だ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "hyuga", StoryPortraitExpression::smiling, {
                "We lead the Asian Final! Don't relax—Cha In-Cheon never stops attacking!",
                "نتقدم في النهائي الآسيوي! لا تتراخوا فتشا إن تشون لا يتوقف عن الهجوم!",
                "アジア最終決戦をリードしたぞ！だが車仁天は最後まで狙ってくるぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::exhausted, {
                "They match every attack with fierce determination. Give it all in the second half!",
                "يردون على كل هجمة بعزيمة شرسة. لنبذل كل ما لدينا في الشوط الثاني!",
                "凄まじい執念だ……後半は俺たちの想いを全てボールに込めよう！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::shocked, {
                "South Korea leads! This is our ticket to Brazil—unleash our special shots now!",
                "كوريا الجنوبية تتقدم! هذه بطاقتنا إلى البرازيل — أطلقوا التسديدات الخاصة!",
                "韓国にリードされた！ブラジル行きの切符を逃すな、必殺シュートで逆転だ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "sha_shungun", StoryPortraitExpression::shouting, {
                "Asia's ticket belongs to South Korea! Take our Twin Striker Volley!",
                "بطاقة آسيا من حق كوريا الجنوبية! تصدوا لتسديدتنا الصاروخية!",
                "アジア代表の座は渡さない！俺たちのコンビネーションを止められるか！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "We qualified as Asian Champions! Next stop—the World Youth Cup in Brazil!",
                "تأهلنا أبطالاً لآسيا! المحطة التالية: كأس العالم للشباب في البرازيل!",
                "やった、アジア予選突破だ！いざ、ブラジルのワールドユース本大会へ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "hyuga", StoryPortraitExpression::exhausted, {
                "Won the Asian Final by a single goal... Korea fought like lions! Brazil, here we come!",
                "حسمنا نهائي آسيا بهدف يتيم... قاتلت كوريا بشراسة! إلى البرازيل!",
                "1点差で韓国を振り切った……凄まじい決戦だった。行くぞブラジル！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "hyuga", StoryPortraitExpression::shouting, {
                "We are NOT missing the World Youth Cup! Stand up—we take Korea down right now!",
                "لن نغيب عن كأس العالم للشباب! انهضوا — سنهزم كوريا في هذه الإعادة!",
                "ここでワールドユース行きを逃してたまっか！もう一度、全力でぶっ潰す！"
            }}
        }}
    },
    {
        23u, CampaignStoryArc::world_youth,
        {"Stage 23: Brazil Camp Warm-Up", "المرحلة \u206623\u2069: ودية معسكر البرازيل", "第23戦・ブラジル合宿テストマッチ"},
        {"Vasco da Gama", "فاسكو دا غاما", "バスコ・ダ・ガマ"},
        "amaro",
        {"vasco_samba_drive", "samba_drive", "amaro", StoryPortraitExpression::determined, {
            "Amaro weaves through with Samba Drive!", "أمارو ينطلق بمهارة السامبا البرازيلية!", "アマロのサンバドリブルが迫る！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "roberto", StoryPortraitExpression::smiling, {
                "Welcome back to Brazil, Japan! Test your new combinations against Vasco da Gama!",
                "أهلاً بكم في البرازيل يا منتخب اليابان! اختبروا خططكم الجديدة أمام فاسكو دا غاما!",
                "ようこそブラジルへ！バスコ・ダ・ガマを相手に今の実力を試せ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "roberto", StoryPortraitExpression::smiling, {
                "Your Cyclone and Twin Shot timing looks sharp! Keep refining your link play.",
                "توقيت تسديدتكم المزدوجة والإعصار حاد للغاية! واصلوا صقل التمريرات.",
                "新しい連携もシュートも冴えているな！このまま仕上げていこう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::determined, {
                "The Brazilian tempo is faster than Asia's. Keep tuning our timing before the Cup.",
                "الإيقاع البرازيلي أسرع من آسيا. لنضبط توقيتنا قبل دور المجموعات.",
                "ブラジルのリズムはアジアより速い。本大会前にしっかりタイミングを合わせよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "roberto", StoryPortraitExpression::neutral, {
                "Better to learn from Brazilian speed in a warm-up than in the finals. Adjust now!",
                "من الأفضل أن نتعلم من سرعتهم في الودية قبل النهائيات. صححوا المسار الآن!",
                "本大会の前にブラジルの速さを知れて良かったな。後半で修正しろ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "amaro", StoryPortraitExpression::determined, {
                "Show us if Japan's #10 is ready for the world's finest clubs!",
                "أرونا إن كان رقم \u206610\u2069 في اليابان مستعداً لأقوى أندية العالم!",
                "日本の10番が世界の舞台で通用するか、ここで試してやる！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "roberto", StoryPortraitExpression::smiling, {
                "Impressive warm-up win! Japan is ready for the World Youth Cup kickoff!",
                "انتصار تحضيري مذهل! اليابان جاهزة لافتتاح كأس العالم للشباب!",
                "見事な勝利だ！これでワールドユース本大会へ万全の態勢で臨めるぞ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "roberto", StoryPortraitExpression::neutral, {
                "A promising warm-up—but the true World Youth giants begin next match.",
                "مباراة تحضيرية مبشرة — لكن عمالقة شباب العالم يبدأون من المباراة القادمة.",
                "いいテストマッチだったな。だが本当の世界の壁はここからだぞ。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::determined, {
                "Vasco showed us what world pace looks like. Let us replay and beat it!",
                "أظهر لنا فاسكو حقيقة الإيقاع العالمي. لنعد المباراة ونتفوق عليهم!",
                "世界のスピードを痛感したな……もう一戦挑んで手応えを掴むぞ！"
            }}
        }}
    },
    {
        24u, CampaignStoryArc::world_youth,
        {"Stage 24: World Youth Opener", "المرحلة \u206624\u2069: افتتاح بطولة العالم للشباب", "第24戦・ワールドユース開幕"},
        {"Poland Youth", "شباب بولندا", "ポーランドユース"},
        "maher",
        {"poland_lightning_counter", "lightning_counter", "maher", StoryPortraitExpression::shouting, {
            "Maher strikes on Poland's counter!", "ماهر يسدد في هجمة بولندا المرتدة الخاطفة!", "マーヘルの電光石火のシュート！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "World Youth Cup Matchday 1! Let us show the world Japanese football!",
                "الجولة \u20661\u2069 من كأس العالم للشباب! لنُرِ العالم كرة القدم اليابانية!",
                "ワールドユース本大会第1戦！日本のサッカーを世界に見せつけよう！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "tsubasa", StoryPortraitExpression::smiling, {
                "Strong opening 45 minutes! Keep cutting off Maher's long-range lanes.",
                "أول \u206645\u2069 دقيقة قوية! واصلوا إغلاق مسارات تسديد ماهر البعيدة.",
                "いい前半だった！後半もマーヘルにシュートコースを空けるなよ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "misaki", StoryPortraitExpression::neutral, {
                "Poland's Maher fires on sight—keep defenders between him and the box.",
                "ماهر يسدد فور سنوح الفرصة — أبقوا مدافعين أمامه دائماً.",
                "ポーランドのマーヘルは少しでも空くと撃ってくる。寄せを遅らせるな。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "misaki", StoryPortraitExpression::shocked, {
                "Poland's counter put us behind! Push our line up with calm passing!",
                "وضعتنا مرتدة بولندا في الخلف! تقدموا بهدوء وتبادلوا الكرة!",
                "カウンターで先制された！焦らずパスを繋いで主導権を取り戻そう！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "maher", StoryPortraitExpression::shouting, {
                "Japan won't survive Poland's lightning counterattacks!",
                "لن تصمد اليابان أمام هجمات بولندا المرتدة الصاعقة!",
                "ポーランドの電光石火のカウンターを受けてみろ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "First World Youth victory secured! Now onward through the group stage!",
                "تحقق أول انتصار في بطولة العالم! لنواصل التقدم في دور المجموعات!",
                "本大会初戦突破！この勢いでグループリーグを駆け抜けよう！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "misaki", StoryPortraitExpression::exhausted, {
                "World Youth intensity is real—barely edged Poland by one goal!",
                "حدّة بطولة العالم حقيقية — تفوقنا على بولندا بفارق هدف واحد فقط!",
                "さすが本大会、1点差の厳しい戦いだったな……でも勝ち切った！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::determined, {
                "We stumbled in the World opener, yet the Cup isn't over. Win the rematch!",
                "تعثرنا في افتتاح المونديال، لكن البطولة لم تنتهِ. لنفز في الإعادة!",
                "本大会初戦でつまずいたか……でも諦めない、もう一戦勝ちにいくぞ！"
            }}
        }}
    },
    {
        25u, CampaignStoryArc::world_youth,
        {"Stage 25: Fortress England", "المرحلة \u206625\u2069: حصن إنجلترا الدفاعي", "第25戦・英国の鉄壁"},
        {"England Youth", "شباب إنجلترا", "イングランドユース"},
        "robson",
        {"england_fortress_tackle", "fortress_tackle", "robson", StoryPortraitExpression::determined, {
            "Robson stands tall in England's box!", "روبسون يقف كالحصن في منطقة جزاء إنجلترا!", "ロブソンの強靭なタックルが阻む！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "hyuga", StoryPortraitExpression::shouting, {
                "Robson thinks no forward can break England's defense—I'll smash right through!",
                "يظن روبسون أن أحداً لا يخترق دفاع إنجلترا — سأحطمه بتسديدتي!",
                "ロブソンの壁だろうが関係ねえ！俺のシュートでぶち破ってやる！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "hyuga", StoryPortraitExpression::smiling, {
                "England's fortress already cracked once! Keep pounding their penalty box!",
                "تشقق حصن إنجلترا بالفعل! واصلوا الضغط على منطقة جزائهم!",
                "イングランドの壁に風穴を開けたぞ！後半もガンガン攻め立てろ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "ishizaki", StoryPortraitExpression::exhausted, {
                "Man, English tackles are tough! Good thing we kept our shape in the first half.",
                "التحامات الإنجليز قوية جداً! جيد أننا حافظنا على توازننا في الشوط الأول.",
                "イングランドの当たり、マジで強烈だな……前半をよく耐えたぜ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "hyuga", StoryPortraitExpression::shouting, {
                "England leads off a set piece! No holding back—smash past Robson now!",
                "تقدمت إنجلترا من كرة ثابتة! لا تراجع — حطموا دفاع روبسون الآن!",
                "セットプレーで先制されたか！ロブソンごとゴールをぶち抜くぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "robson", StoryPortraitExpression::determined, {
                "I am Robson, captain of England! Not a single striker gets past me!",
                "أنا روبسون قائد إنجلترا! لن يمر أي مهاجم من أمامي!",
                "イングランド主将ロブソンの前を簡単に通れると思うなよ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "hyuga", StoryPortraitExpression::smiling, {
                "Even England's wall couldn't stop Japan's attack!",
                "حتى جدار إنجلترا لم يصمد أمام هجوم اليابان!",
                "イングランドの壁も打ち破ったぞ！次もぶっ飛ばしてやる！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "ishizaki", StoryPortraitExpression::exhausted, {
                "One goal over Robson feels like three! My legs are numb from those duels!",
                "الفوز على روبسون بهدف واحد يعادل ثلاثة! يا لها من التحامات عنيفة!",
                "ロブソン相手に1点差で勝てただけで十分だぜ……足がパンパンだ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "hyuga", StoryPortraitExpression::determined, {
                "Robson held his box today. Next match, my Tiger Shot tears right through him!",
                "دافع روبسون عن منطقته اليوم. في المرة القادمة ستخترقه تسديدة النمر!",
                "ロブソンに止められたまま終わるかよ！次は必ず打ち破ってやる！"
            }}
        }}
    },
    {
        26u, CampaignStoryArc::world_youth,
        {"Stage 26: Giant Keeper Rashin", "المرحلة \u206626\u2069: الحارس العملاق راشين", "第26戦・鋼鉄の守護神"},
        {"USSR Youth", "شباب الاتحاد السوفيتي", "ソ連ユース"},
        "rashin",
        {"rashin_iron_glove", "iron_glove", "rashin", StoryPortraitExpression::shouting, {
            "Rashin guards the net with Iron Glove!", "راشين يحمي المرمى بقفازه الحديدي!", "ラシーンの鋼鉄のグローブが弾く！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "misugi", StoryPortraitExpression::determined, {
                "Rashin's wingspan covers nearly the entire goal. Combine passes for close-range shots.",
                "ذراعا راشين تغطيان المرمى بالكامل تقريباً. اصنعوا فرصاً قريبة بالتمريرات.",
                "ラシーンの守備範囲は広い。コンビネーションでゴール前まで崩そう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "misugi", StoryPortraitExpression::smiling, {
                "We beat Rashin's reach! Keep pulling their defenders out of position.",
                "تغلبنا على مدى ذراعي راشين! واصلوا إخراج مدافعيهم من مواقعهم.",
                "ラシーンの壁を破ったぞ！このまま崩しの連携を続けよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "hyuga", StoryPortraitExpression::shocked, {
                "He caught my Tiger Shot cleanly\u061F! We need Twin Shots or Cyclone power!",
                "أمسك تسديدة النمر بيديه\u061F! نحتاج إلى التسديدة المزدوجة أو الإعصار لهزيمته!",
                "タイガーショットを止められただと！？ツインかサイクロンで打ち破るしかない！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::determined, {
                "Behind against an unbeaten giant keeper! Combine Hyuga's power with my spin!",
                "متأخرون أمام حارس عملاق! لندمج قوة هيوغا مع دوران تسديدتي!",
                "リードされた上に鉄壁のGKか……日向くんと俺のコンビで打ち破る！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "rashin", StoryPortraitExpression::shouting, {
                "No ordinary strike can pierce the iron wall of Rashin!",
                "لا تسديدة عادية تخترق الجدار الحديدي للحارس راشين!",
                "並のシュートでこのラシーンのゴールを割ることはできない！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "Combined teamwork cracked even Rashin's fortress!",
                "العمل الجماعي المتكامل اخترق حتى حصن راشين!",
                "みんなの力を合わせたシュートが、ついにラシーンを破った！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "hyuga", StoryPortraitExpression::exhausted, {
                "Only one shot slipped past Rashin all match—and it was enough to win!",
                "تسديدة واحدة فقط تجاوزت راشين طوال المباراة — وكانت كافية للفوز!",
                "ラシーンから奪った貴重な1点が決勝点だ……凄いキーパーだったぜ。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "misugi", StoryPortraitExpression::shocked, {
                "Rashin denied every angle today. Create higher-power combos in the rematch!",
                "أغلق راشين كل الزوايا اليوم. لنصنع تسديدات ثنائية أقوى في الإعادة!",
                "ラシーンを攻略しきれなかった……次はさらに強力なコンビ技で挑もう！"
            }}
        }}
    },
    {
        27u, CampaignStoryArc::world_youth,
        {"Stage 27: Artistic France", "المرحلة \u206627\u2069: أناقة فرنسا الفنية", "第27戦・華麗なるフランス"},
        {"France Youth", "شباب فرنسا", "フランスユース"},
        "pierre",
        {"pierre_slider_shot", "slider_shot", "pierre", StoryPortraitExpression::determined, {
            "Pierre curves the Slider Shot!", "بيير يطلق التسديدة المنزلقة الأنيقة!", "ピエールのスライダーシュート発動！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "misaki", StoryPortraitExpression::smiling, {
                "Pierre! Let us play the cleanest, most brilliant duel of the World Youth Cup!",
                "بيير! لنقدم أجمل وأرقى مواجهة كروية في بطولة العالم للشباب!",
                "ピエール！ワールドユースで最高の勝負をしよう！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "misaki", StoryPortraitExpression::smiling, {
                "Ahead against France's finest! Stay graceful under Pierre's midfield pressure.",
                "متقدمون أمام نخبة فرنسا! حافظوا على الهدوء تحت ضغط بيير في الوسط.",
                "フランス相手にリードだ！ピエールの華麗な攻めにも冷静に対応しよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::determined, {
                "Pierre's Slider Shot and Napoleon's power test both our keeper and midfield.",
                "تسديدة بيير المنحنية وقوة نابليون تختبران حارسنا وخط وسطنا معاً.",
                "ピエールのスライダーシュートとナポレオンの砲撃、どちらも一瞬も油断できない。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "misaki", StoryPortraitExpression::exhausted, {
                "Pierre's combination play put France ahead! Time to show Japan's Golden Duo!",
                "منح لعب بيير الجماعي التقدم لفرنسا! حان وقت تألق الثنائي الذهبي!",
                "ピエールとナポレオンにリードされた！俺たちのゴールデンコンビで返すぞ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "pierre", StoryPortraitExpression::determined, {
                "En garde, Misaki! Witness the beauty of my Slider Shot!",
                "استعد يا ميساكي! شاهد جمال تسديدتي المنحنية!",
                "いくよ、岬！僕のスライダーシュートの輝きを見せる時だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "pierre", StoryPortraitExpression::smiling, {
                "Magnifique, Japan! May our paths cross again at the top of the world.",
                "رائع يا منتخب اليابان! أتمنى أن نلتقي مجدداً على قمة العالم.",
                "見事だよ、日本！また世界の頂点で戦おう、岬！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "misaki", StoryPortraitExpression::smiling, {
                "What an artistic 1-goal duel, Pierre! I will carry your spirit into the next round!",
                "يا لها من مباراة رائعة بفارق هدف يا بيير! سأحمل روحك للدور القادم!",
                "最高の1点差勝負だったよ、ピエール！この誇りを胸に次へ進むよ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "misaki", StoryPortraitExpression::determined, {
                "Pierre's elegance outshone us today. We owe France an even finer rematch!",
                "تفوق علينا تألق بيير اليوم. ندين لفرنسا بمباراة إعادة أجمل!",
                "ピエールの輝きに負けるわけにはいかない！もう一度最高の勝負をしよう！"
            }}
        }}
    },
    {
        28u, CampaignStoryArc::world_youth,
        {"Stage 28: Aztec Rhythm", "المرحلة \u206628\u2069: إيقاع الأزتيك المكسيكي", "第28戦・陽気なアステカ"},
        {"Mexico Youth", "شباب المكسيك", "メキシコユース"},
        "espadas",
        {"espadas_miracle_save", "miracle_save", "espadas", StoryPortraitExpression::shouting, {
            "Espadas leaps for a Miracle Save!", "إسباداس يطير لصدٍ بهلواني معجز!", "エスパダスのミラクルセーブ発動！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "Mexico's Espadas leaps like an acrobat and joins attacks from deep!",
                "حارس المكسيك إسباداس يقفز بمرونة مذهلة ويشارك في بناء الهجمات!",
                "メキシコのエスパダスは驚異的な跳躍力を持つ攻撃的GKだ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "wakabayashi", StoryPortraitExpression::smiling, {
                "Clean lead! Keep reading Espadas's sudden surges out of his goal area.",
                "تقدم نظيف! واصلوا قراءة اندفاعات إسباداس المفاجئة خارج منطقته.",
                "いいリードだ！エスパダスの飛び出しにも冷静に対処できているな。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "wakabayashi", StoryPortraitExpression::neutral, {
                "Stay disciplined against their sudden overlaps. Wait for a clear angle to shoot.",
                "حافظوا على الانضباط أمام انطلاقاتهم المفاجئة وانتظروا زاوية واضحة للتسديد.",
                "相手の変則的な動きに惑わされるな。確実なコースを狙って撃とう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::shocked, {
                "Mexico's tempo flip caught us trailing! Catch Espadas out of position on counters!",
                "إيقاع المكسيك المتقلب وضعنا في الخلف! استغلوا تقدمه في المرتدات!",
                "メキシコの変則リズムにリードされた！エスパダスの裏を突いて逆転だ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "espadas", StoryPortraitExpression::shouting, {
                "Nobody scores past Mexico's Miracle Keeper!",
                "لن يسجل أحد في مرمى الحارس المعجزة للمكسيك!",
                "ミラクルキーパーのゴールは誰にも割らせないぜ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "What an acrobatic battle! Japan marches on to face Europe's finest!",
                "يا لها من مباراة استعراضية مثيرة! اليابان تتقدم لمواجهة نخبة أوروبا!",
                "すごいアクロバットだった……さあ、次はヨーロッパの強豪だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "wakabayashi", StoryPortraitExpression::neutral, {
                "Espadas turned away everything except that single winner. Tough 1-goal escape.",
                "صد إسباداس كل شيء عدا هدف الفوز الوحيد. انتصار صعب بفارق هدف.",
                "エスパダスが何本も止めやがったが、最後の1点が決まって助かったぜ。"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::exhausted, {
                "Mexico's acrobatic keeper robbed us! Adjust our shot angles and go again!",
                "سرق منا الحارس البهلواني الفوز! لنعدّل زوايا التسديد ونحاول مجدداً!",
                "エスパダスの跳躍に翻弄された……角度を変えて再挑戦だ！"
            }}
        }}
    },
    {
        29u, CampaignStoryArc::world_youth,
        {"Stage 29: Golden Right Arm", "المرحلة \u206629\u2069: الذراع اليمنى الذهبية", "第29戦・黄金の右腕"},
        {"Italy Youth", "شباب إيطاليا", "イタリアユース"},
        "hernandez",
        {"hernandez_golden_arm", "golden_right_arm", "hernandez", StoryPortraitExpression::determined, {
            "Hernandez raises the Golden Right Arm!", "هيرنانديز يرفع الذراع اليمنى الذهبية!", "ヘルナンデスの黄金の右腕が唸る！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "hyuga", StoryPortraitExpression::determined, {
                "Gino Hernandez calls his right arm invincible. Let us put that claim to the test!",
                "يصف جينو هيرنانديز ذراعه اليمنى بأنها لا تُقهر. لنختبر ذلك على أرض الملعب!",
                "ヘルナンデスの黄金の右腕だろうが、俺たちのシュートで打ち砕く！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "hyuga", StoryPortraitExpression::smiling, {
                "So much for invincible—we broke his Golden Arm once! Don't let Italy counter!",
                "هكذا إذن لا تُقهر؟! لقد هزمنا ذراعه الذهبية مرة! لا تسمحوا لهم بالرد!",
                "黄金の右腕も俺たちの前には通じねえ！後半も気を緩めず攻めろ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::exhausted, {
                "Italy's Catenaccio bends without breaking... Overload their wings to create space.",
                "دفاع الكاتيناتشو الإيطالي صلب للغاية... اضغطوا عبر الأجنحة لخلق المساحات.",
                "イタリアのカテナチオは堅い……サイドから揺さぶって綻びを作ろう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "hyuga", StoryPortraitExpression::shouting, {
                "Italy stole one goal and shut the gate! Target Hernandez's left side non-stop!",
                "خطفت إيطاليا هدفاً وأغلقت المرمى! استهدفوا الجانب الأيسر لهيرنانديز!",
                "1点奪って完全に引かれたか！ヘルナンデスの左サイドを徹底的に狙え！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "hernandez", StoryPortraitExpression::determined, {
                "With my Golden Right Arm, Italy's goal remains spotless!",
                "بذراعي اليمنى الذهبية، سيبقى مرمى إيطاليا عصياً على الاختراق!",
                "この黄金の右腕がある限り、イタリアのゴールは完璧だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "hyuga", StoryPortraitExpression::smiling, {
                "We broke the Catenaccio! Every shot counted right up to the whistle!",
                "لقد كسرنا الكاتيناتشو! كل تسديدة صنعت الفارق حتى الصافرة!",
                "カテナチオをこじ開けたぞ！最高のゴールだったな！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "hernandez", StoryPortraitExpression::shocked, {
                "Impossible... My Golden Right Arm defeated by one decisive shot!",
                "مستحيل... ذراعي اليمنى الذهبية هُزمت بتسديدة حاسمة واحدة!",
                "馬鹿な……この黄金の右腕が、わずか1本のシュートに破られるなんて！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::determined, {
                "Hernandez kept a clean sheet against us. Bring sharper special shots next time!",
                "حافظ هيرنانديز على شباكه نظيفة أمامنا. لنعد بتسديدات خاصة أقوى!",
                "ヘルナンデスの壁を抜けなかった……次は必殺シュートの連撃で破る！"
            }}
        }}
    },
    {
        30u, CampaignStoryArc::world_youth,
        {"Stage 30: Total Football", "المرحلة \u206630\u2069: الكرة الشاملة الهولندية", "第30戦・トータルフットボール"},
        {"Netherlands Youth", "شباب هولندا", "オランダユース"},
        "liberta",
        {"netherlands_total_wave", "total_football_wave", "liberta", StoryPortraitExpression::shouting, {
            "Netherlands surges in a 5-man wave!", "هولندا تندفع بموجة خماسية شاملة!", "オランダの5人同時波状攻撃！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "misugi", StoryPortraitExpression::shocked, {
                "Netherlands rotates every outfielder seamlessly! Track zones, not single markers.",
                "هولندا تبدّل مراكز جميع اللاعبين بسلاسة! راقبوا المساحات لا الأسماء فقط.",
                "オランダは全員がポジションを入れ替えるトータルフットボールだ！注意しろ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "misugi", StoryPortraitExpression::smiling, {
                "Our zone discipline neutralized Total Football! Keep communicating every switch!",
                "انضباطنا التكتيكي أبطل الكرة الشاملة! واصلوا التواصل عند كل تبديل!",
                "ゾーンの連携でトータルフットボールを抑えているぞ！このまま維持しよう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::determined, {
                "Counter their Total Football with our own fluid triangle combinations!",
                "لنواجه كرتهم الشاملة بتمريراتنا المثلثة السريعة وتعاون الفريق كله!",
                "相手の流動的な動きには、俺たちの連動したパス回しで対抗しよう！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "misugi", StoryPortraitExpression::exhausted, {
                "Their five-man wave overwhelmed our line! Compress the midfield and strike fast!",
                "موجتهم الخماسية أربكت خطنا! ضيّقوا وسط الملعب واضربوا سريعاً!",
                "波状攻撃に崩された……中盤をコンパクトにして速攻で追いつこう！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "liberta", StoryPortraitExpression::shouting, {
                "Five Dutch attackers move as one! Can Japan keep up?",
                "خمسة مهاجمين هولنديين يتحركون كرجل واحد! هل تستطيع اليابان المجاراة؟",
                "俺たちのトータルフットボールの波に飲み込まれるなよ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "misugi", StoryPortraitExpression::smiling, {
                "Tactical discipline carried us through! Now the knockout rounds await!",
                "الانضباط التكتيكي منحنا التفوق! الآن تبدأ الأدوار الإقصائية!",
                "戦術的な規律が勝利を掴んだ！さあ、いよいよ決勝トーナメントだ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::exhausted, {
                "We survived the Total Football storm by one goal! Ready for the knockout stage!",
                "نجونا من عاصفة الكرة الشاملة بهدف واحد! جاهزون لخروج المغلوب!",
                "1点差でオランダを退けた……いよいよ負けられない決勝トーナメントだ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "misugi", StoryPortraitExpression::determined, {
                "We lost track of their rotations. Tighten our zone marks and win the rematch!",
                "فقدنا تتبع تبديلات مراكزهم. لنشدد الرقابة على المساحات ونفز في الإعادة!",
                "ポジションチェンジに翻弄された……戦術を立て直して再挑戦だ！"
            }}
        }}
    },
    {
        31u, CampaignStoryArc::world_youth,
        {"Stage 31: Knockout — Uruguay", "المرحلة \u206631\u2069: دور الـ\u206616\u2069 أمام أوروغواي", "第31戦・決勝T 対ウルグアイ"},
        {"Uruguay Youth", "شباب أوروغواي", "ウルグアイユース"},
        "victorino",
        {"uruguay_panther_volley", "panther_volley", "victorino", StoryPortraitExpression::shouting, {
            "Victorino hits a full-speed Panther Volley!", "فيكتورينو يطلق تسديدة النمر الطائرة!", "ビクトリーノの超高速ボレー発動！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "Knockout round begins! Victorino leads Uruguay's full national youth squad!",
                "بدأت مرحلة خروج المغلوب! فيكتورينو يقود منتخب أوروغواي للشباب بكل قوته!",
                "負ければ終わりのトーナメント！ビクトリーノ率いるウルグアイを迎え撃つ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "wakabayashi", StoryPortraitExpression::determined, {
                "Solid lead in the round of 16! Don't let Victorino slip behind on counters.",
                "تقدم متين في دور الـ\u206616\u2069! لا تسمحوا لفيكتورينو بالانفراد في المرتدات.",
                "ベスト16でいいリードだ！ビクトリーノのカウンターだけは絶対に警戒しろ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "matsuyama", StoryPortraitExpression::exhausted, {
                "Their pace down both wings is relentless. Hold the line and hit on the break!",
                "سرعتهم على الجناحين لا تهدأ. حافظوا على التماسك واضربوا في المرتدات!",
                "両サイドの突破力が凄まじい。粘り強く守ってチャンスを待とう。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "wakabayashi", StoryPortraitExpression::shouting, {
                "Knockout football leaves zero margin! Push forward and answer Uruguay right now!",
                "مباريات خروج المغلوب لا تقبل التراخي! هاجموا وعادلوا النتيجة فوراً!",
                "負けたら終わりなんだぞ！全員で前を向いて今すぐ追いつくんだ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "victorino", StoryPortraitExpression::shouting, {
                "This time I'll race straight past Wakabayashi as well!",
                "هذه المرة سأتجاوز حتى واكاباياشي بسرعتي!",
                "今度こそ若林からもゴールを奪ってやるぞ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "wakabayashi", StoryPortraitExpression::determined, {
                "Not on my watch, Victorino. On to the quarterfinals against Argentina!",
                "ليس في مرمى غينزو يا فيكتورينو. إلى ربع النهائي أمام الأرجنتين!",
                "そう簡単には抜かせんぞ、ビクトリーノ。次は準々決勝、アルゼンチンだ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "matsuyama", StoryPortraitExpression::smiling, {
                "Surviving a 1-goal knockout thriller makes this squad unbreakable! Bring on Argentina!",
                "النجاة من مباراة إقصائية بفارق هدف يجعل فريقنا لا يُقهر! أهلاً بالأرجنتين!",
                "1点差のトーナメントを勝ち抜いたぞ！この勢いでアルゼンチンも倒す！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::shocked, {
                "Knocked out by Uruguay?! No—our World Youth dream continues! Retry the round!",
                "هل نخرج أمام أوروغواي؟! لا، حلمنا العالمي لن ينتهي هنا! لنعد المواجهة!",
                "ここで敗退なんて認めない！何度でも立ち上がってウルグアイを破る！"
            }}
        }}
    },
    {
        32u, CampaignStoryArc::world_youth,
        {"Stage 32: Quarterfinal — Genius Diaz", "المرحلة \u206632\u2069: ربع النهائي أمام العبقري دياز", "第32戦・準々決勝 対アルゼンチン"},
        {"Argentina Youth", "شباب الأرجنتين", "アルゼンチンユース"},
        "diaz",
        {"diaz_bicycle_genius", "bicycle_drive", "diaz", StoryPortraitExpression::smiling, {
            "Diaz spins into a Genius Overhead!", "دياز يرتقي لمقصية عبقري التانغو!", "ディアスの天才オーバーヘッド炸裂！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "tsubasa", StoryPortraitExpression::determined, {
                "Quarterfinal! Juan Diaz and Alan Pascal bring dazzling Argentine flair.",
                "ربع النهائي! خوان دياز وآلان باسكال يجلبان سحر الكرة الأرجنتينية.",
                "準々決勝はアルゼンチン！天才ディアスとパスカルのコンビに挑む！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "tsubasa", StoryPortraitExpression::smiling, {
                "We lead the quarterfinal! Stay glued to Diaz—he can turn a match in ten seconds.",
                "نتقدم في ربع النهائي! راقبوا دياز عن قرب فهو يقلب المباراة في ثوانٍ.",
                "準々決勝をリードしている！だがディアスの一瞬の閃きだけは要注意だ。"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::shocked, {
                "Diaz dribbled through four defenders alone! Double-team his pivot!",
                "راوغ دياز أربعة مدافعين وحده! يجب أن نحاصره بلاعبين عند استلامه الكرة!",
                "ディアスの個人技が凄すぎる……二人で挟み込んで自由にさせないぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "diaz", StoryPortraitExpression::smiling, {
                "Trailing already, Japan? Better catch up quick if you want to reach the final four!",
                "هل تأخرتم بالفعل يا يابان؟ أسرعوا إن أردتم بلوغ المربع الذهبي!",
                "もう追いつけないのかい、日本？準決勝へ行きたいなら本気を見せてよ！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "diaz", StoryPortraitExpression::smiling, {
                "Let us dance, Japanese #10! Show me who truly rules the #10 shirt!",
                "لنتبارز أيها الرقم \u206610\u2069 الياباني! لنرَ من يستحق قميص الرقم \u206610\u2069!",
                "さあ踊ろうぜ、日本の10番！どちらが本物の10番か勝負だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "We defeated Diaz's Argentina decisively! On to the World Youth Semifinal!",
                "هزمنا أرجنتين دياز بجدارة! إلى نصف نهائي كأس العالم للشباب!",
                "ディアスのアルゼンチンに堂々の勝利だ！いよいよワールドユース準決勝！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::exhausted, {
                "What an exhausting 1-goal duel with Diaz... Semifinals, here comes Japan!",
                "يا له من صراع منهك بفارق هدف أمام دياز... نصف النهائي، ها نحن قادمون!",
                "ディアスとの1点差勝負は本当に痺れた……ついに準決勝進出だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "tsubasa", StoryPortraitExpression::determined, {
                "Diaz outdanced us this time. I won't yield the #10 duel—back onto the pitch!",
                "تفوق علينا دياز هذه المرة. لن أتخلى عن تحدي الرقم \u206610\u2069 — هيا للإعادة!",
                "ディアスに負けたまま終わるか……10番対決、もう一度決着をつけるぞ！"
            }}
        }}
    },
    {
        33u, CampaignStoryArc::world_youth,
        {"Stage 33: Semifinal — Young Emperor", "المرحلة \u206633\u2069: نصف النهائي أمام الإمبراطور", "第33戦・準決勝 対西ドイツ"},
        {"West Germany Youth", "شباب ألمانيا الغربية", "西ドイツユース"},
        "schneider",
        {"schneider_fire_shot", "fire_shot", "schneider", StoryPortraitExpression::shouting, {
            "Emperor Schneider blazes the Fire Shot!", "الإمبراطور شنايدر يلهب الملعب بالتسديدة النارية!", "皇帝シュナイダーのファイヤーショット！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "wakabayashi", StoryPortraitExpression::determined, {
                "Semifinal against West Germany! Schneider and Phantom Keeper Müller await!",
                "نصف النهائي أمام ألمانيا الغربية! شنايدر والحارس العملاق مولر أمامنا!",
                "準決勝は西ドイツ！シュナイダーと幻のキーパー・ミューラーが相手だ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "wakabayashi", StoryPortraitExpression::determined, {
                "We lead the Young Emperor! Don't blink—Schneider's Fire Shot strikes from anywhere!",
                "نتقدم على الإمبراطور الشاب! لا ترمشوا فتسديدة شنايدر النارية تنطلق من أي مكان!",
                "皇帝相手にリードしている！だがシュナイダーは一瞬の隙で撃ってくるぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "hyuga", StoryPortraitExpression::shocked, {
                "Müller stopped my Neo Tiger Shot with one hand\u061F! We can't give up now!",
                "صد مولر تسديدة النمر المطورة بيد واحدة\u061F! لن نستسلم الآن مهما حدث!",
                "ミューラーに片手で止められただと！？だがここで折れるわけにはいかねえ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::exhausted, {
                "Germany leads and Müller blocks the goal... Combine everything for a comeback!",
                "ألمانيا متقدمة ومولر يسد المرمى... لندمج كل قوانا لقلب النتيجة!",
                "西ドイツにリードされた……でも諦めない！全員の力でミューラーを破ろう！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "schneider", StoryPortraitExpression::shouting, {
                "Feel the heat of the Young Emperor—Fire Shot!!",
                "تذوقوا لهيب الإمبراطور الشاب — التسديدة النارية!!",
                "若き皇帝の力を見せてやる！ファイヤーショット！！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "We defeated West Germany!! One last match—Brazil in the World Youth Final!",
                "لقد هزمنا ألمانيا الغربية!! بقيت مباراة أخيرة — البرازيل في نهائي العالم!",
                "西ドイツに勝ったぞ！！残るはあと一つ、ブラジルとの決勝戦だ！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::exhausted, {
                "A miraculous 1-goal win over Schneider and Müller! We are going to the Final!!",
                "فوز إعجازي بفارق هدف على شنايدر ومولر! نحن ذاهبون إلى النهائي الكبير!!",
                "1点差の奇跡の逆転勝利だ！！ついにワールドユース決勝進出だ！！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "wakabayashi", StoryPortraitExpression::determined, {
                "Schneider burned through us today. Stand back up—we are reaching that Final!",
                "تفوق علينا شنايدر اليوم. انهضوا — سنصل إلى النهائي في المرة القادمة!",
                "シュナイダーの炎に屈してたまっか！何度でも立ち上がって決勝へ行くぞ！"
            }}
        }}
    },
    {
        34u, CampaignStoryArc::world_youth,
        {"Stage 34: World Youth Grand Final", "المرحلة \u206634\u2069: النهائي الكبير أمام البرازيل", "第34戦・ワールドユース決勝"},
        {"Brazil Youth", "شباب البرازيل", "ブラジルユース"},
        "coimbra",
        {"coimbra_mach_shot", "mach_shot", "coimbra", StoryPortraitExpression::shouting, {
            "Coimbra unleashes the supersonic Mach Shot!", "كوامبرا يطلق تسديدة ماخ الأسرع من الصوت!", "コインブラの超音速マッハシュート！"
        }},
        {{
            {StoryBeatKind::pre_match, StoryScoreCondition::any, "roberto", StoryPortraitExpression::determined, {
                "Show me everything you have built, Tsubasa! Here comes Brazil at full strength!",
                "أرني كل ما بنيته يا تسوباسا! ها هي البرازيل بكامل قوتها في النهائي الكبير!",
                "翼、お前が築き上げた全てを見せてくれ！これがブラジルの全力だ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::leading, "tsubasa", StoryPortraitExpression::determined, {
                "We lead Brazil in the World Final!! Stay focused—Coimbra hasn't even peaked yet!",
                "نتقدم على البرازيل في النهائي العالمي!! حافظوا على التركيز فكوامبرا قادم!",
                "ブラジル相手にリードしている！！だが後半からコインブラが本気を出すぞ！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::tied, "tsubasa", StoryPortraitExpression::exhausted, {
                "Brazil's speed and technique are beyond anything we faced... Yet we will never quit!",
                "سرعة البرازيل ومهارتها تفوق كل ما واجهناه... ومع ذلك لن نستسلم أبداً!",
                "ブラジルの強さは想像以上だ……でも、俺たちの夢はここで終わらない！"
            }},
            {StoryBeatKind::halftime, StoryScoreCondition::trailing, "tsubasa", StoryPortraitExpression::shocked, {
                "Brazil took the lead in the Final... No matter the gap, let us play our hearts out!",
                "تقدمت البرازيل في النهائي... مهما كان الفارق، سنلعب بكل قلوبنا حتى النهاية!",
                "決勝でブラジルにリードされた……でも最後の一秒まで奇跡を信じよう！"
            }},
            {StoryBeatKind::rival_showdown, StoryScoreCondition::any, "coimbra", StoryPortraitExpression::shouting, {
                "I am Coimbra! Watch the Mach Shot tear across the Maracanã!",
                "أنا كوامبرا! شاهدوا تسديدة ماخ تخترق سماء ماراكانا!",
                "俺はコインブラ！マッハシュートの閃光を見せてやる！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::victory, "tsubasa", StoryPortraitExpression::smiling, {
                "We are the World Youth Champions!! Thank you, Roberto—thank you, everyone!",
                "نحن أبطال العالم للشباب!! شكراً لك يا روبرتو — شكراً لكم جميعاً!",
                "やった……ワールドユース優勝だ！！ロベルト、みんな、ありがとう！！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::narrow_win, "tsubasa", StoryPortraitExpression::smiling, {
                "One unforgettable final goal crowned Japan Champions of the World!!",
                "هدف أخير لا يُنسى توّج اليابان أبطالاً لكأس العالم للشباب!!",
                "劇的な1点差でブラジルを破り、日本が世界の頂点に立ったんだ！！"
            }},
            {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry, "roberto", StoryPortraitExpression::determined, {
                "Brazil stood tall today, Tsubasa. Rise once more and claim the world crown!",
                "صمدت البرازيل اليوم يا تسوباسا. انهض من جديد وانتزع تاج العالم!",
                "今日はブラジルが上回ったな、翼。もう一度立ち上がって頂点を掴み取れ！"
            }}
        }}
    }
};

static_assert(sizeof(kStageSeeds) / sizeof(kStageSeeds[0]) == kTotalCampaignStoryStages,
              "Story catalog must define exactly 34 stages");

bool decode_utf8_scalars_checked(std::string_view utf8, std::vector<char32_t>& out) {
    out.clear();
    std::size_t i = 0;
    const std::size_t n = utf8.size();
    while (i < n) {
        const auto b0 = static_cast<unsigned char>(utf8[i]);
        char32_t cp = 0;
        std::size_t extra = 0;
        if (b0 <= 0x7Fu) {
            cp = b0;
            extra = 0;
        } else if (b0 >= 0xC2u && b0 <= 0xDFu) {
            cp = b0 & 0x1Fu;
            extra = 1;
        } else if (b0 >= 0xE0u && b0 <= 0xEFu) {
            cp = b0 & 0x0Fu;
            extra = 2;
        } else if (b0 >= 0xF0u && b0 <= 0xF4u) {
            cp = b0 & 0x07u;
            extra = 3;
        } else {
            return false;
        }
        if (i + extra >= n) {
            return false;
        }
        for (std::size_t k = 1; k <= extra; ++k) {
            const auto bk = static_cast<unsigned char>(utf8[i + k]);
            if ((bk & 0xC0u) != 0x80u) {
                return false;
            }
            if (k == 1) {
                if (b0 == 0xE0u && bk < 0xA0u) return false;
                if (b0 == 0xEDu && bk > 0x9Fu) return false;
                if (b0 == 0xF0u && bk < 0x90u) return false;
                if (b0 == 0xF4u && bk > 0x8Fu) return false;
            }
            cp = (cp << 6u) | (bk & 0x3Fu);
        }
        if (cp == 0xFFFDu) {
            return false;
        }
        out.push_back(cp);
        i += 1u + extra;
    }
    return true;
}

bool is_arabic_scalar(char32_t cp) noexcept {
    return (cp >= 0x0600u && cp <= 0x06FFu) ||
           (cp >= 0x0750u && cp <= 0x077Fu) ||
           (cp >= 0x08A0u && cp <= 0x08FFu) ||
           (cp >= 0xFB50u && cp <= 0xFDFFu) ||
           (cp >= 0xFE70u && cp <= 0xFEFFu);
}

bool is_japanese_scalar(char32_t cp) noexcept {
    return (cp >= 0x3040u && cp <= 0x309Fu) ||
           (cp >= 0x30A0u && cp <= 0x30FFu) ||
           (cp >= 0x4E00u && cp <= 0x9FFFu) ||
           (cp >= 0xFF66u && cp <= 0xFF9Fu);
}

bool is_cjk_wide_scalar(char32_t cp) noexcept {
    return (cp >= 0x3000u && cp <= 0x30FFu) ||
           (cp >= 0x31F0u && cp <= 0x31FFu) ||
           (cp >= 0x3400u && cp <= 0x4DBFu) ||
           (cp >= 0x4E00u && cp <= 0x9FFFu) ||
           (cp >= 0xF900u && cp <= 0xFAFFu) ||
           (cp >= 0xFF01u && cp <= 0xFF60u);
}

bool is_zero_width_scalar(char32_t cp) noexcept {
    return (cp >= 0x0610u && cp <= 0x061Au) ||
           (cp >= 0x064Bu && cp <= 0x065Fu) ||
           cp == 0x0670u ||
           (cp >= 0x06D6u && cp <= 0x06DCu) ||
           (cp >= 0x06DFu && cp <= 0x06E4u) ||
           (cp >= 0x06E7u && cp <= 0x06E8u) ||
           (cp >= 0x06EAu && cp <= 0x06EDu) ||
           (cp >= 0x0300u && cp <= 0x036Fu) ||
           (cp >= 0xFE00u && cp <= 0xFE0Fu) ||
           cp == 0x200Eu || cp == 0x200Fu ||
           (cp >= 0x202Au && cp <= 0x202Eu) ||
           (cp >= 0x2066u && cp <= 0x2069u);
}

bool is_ltr_token_char(char32_t cp) noexcept {
    return (cp >= U'0' && cp <= U'9') ||
           (cp >= U'A' && cp <= U'Z') ||
           (cp >= U'a' && cp <= U'z');
}

bool has_non_whitespace(const std::vector<char32_t>& scalars) noexcept {
    for (char32_t cp : scalars) {
        if (cp != U' ' && cp != U'\t' && cp != U'\n' && cp != U'\r' && cp != 0x3000u) {
            return true;
        }
    }
    return false;
}

std::size_t count_display_columns(const std::vector<char32_t>& scalars) noexcept {
    std::size_t cols = 0u;
    for (char32_t cp : scalars) {
        if (is_zero_width_scalar(cp)) {
            continue;
        }
        cols += is_cjk_wide_scalar(cp) ? 2u : 1u;
    }
    return cols;
}

void validate_trilingual_field(
    const CampaignStoryText& field,
    std::string_view context,
    std::size_t max_display_columns) {
    std::vector<char32_t> scalars;

    if (!decode_utf8_scalars_checked(field.en, scalars) || !has_non_whitespace(scalars)) {
        throw std::invalid_argument(std::string(context) + ": invalid or empty EN text");
    }
    if (count_display_columns(scalars) > max_display_columns) {
        throw std::invalid_argument(std::string(context) + ": EN text exceeds UI display column budget");
    }

    if (!decode_utf8_scalars_checked(field.ar, scalars) || !has_non_whitespace(scalars)) {
        throw std::invalid_argument(std::string(context) + ": invalid or empty AR text");
    }
    if (count_display_columns(scalars) > max_display_columns) {
        throw std::invalid_argument(std::string(context) + ": AR text exceeds UI display column budget");
    }
    bool saw_arabic = false;
    int isolate_depth = 0;
    for (char32_t cp : scalars) {
        if (is_arabic_scalar(cp)) {
            saw_arabic = true;
        } else if (cp == 0x2066u || cp == 0x2067u || cp == 0x2068u) {
            ++isolate_depth;
        } else if (cp == 0x2069u) {
            --isolate_depth;
            if (isolate_depth < 0) {
                throw std::invalid_argument(std::string(context) + ": unbalanced PDI in AR text");
            }
        } else if (is_ltr_token_char(cp) && isolate_depth <= 0) {
            throw std::invalid_argument(std::string(context) + ": unisolated ASCII/digit in AR text");
        }
    }
    if (isolate_depth != 0) {
        throw std::invalid_argument(std::string(context) + ": unclosed Unicode isolate in AR text");
    }
    if (!saw_arabic) {
        throw std::invalid_argument(std::string(context) + ": missing Arabic script in AR text");
    }

    if (!decode_utf8_scalars_checked(field.ja, scalars) || !has_non_whitespace(scalars)) {
        throw std::invalid_argument(std::string(context) + ": invalid or empty JA text");
    }
    if (count_display_columns(scalars) > max_display_columns) {
        throw std::invalid_argument(std::string(context) + ": JA text exceeds UI display column budget");
    }
    bool saw_japanese = false;
    for (char32_t cp : scalars) {
        if (is_japanese_scalar(cp)) {
            saw_japanese = true;
            break;
        }
    }
    if (!saw_japanese) {
        throw std::invalid_argument(std::string(context) + ": missing Japanese Kana/Kanji in JA text");
    }
}

bool is_valid_kind_condition_pair(StoryBeatKind kind, StoryScoreCondition cond) noexcept {
    switch (kind) {
    case StoryBeatKind::pre_match:
    case StoryBeatKind::rival_showdown:
        return cond == StoryScoreCondition::any;
    case StoryBeatKind::halftime:
        return cond == StoryScoreCondition::leading ||
               cond == StoryScoreCondition::tied ||
               cond == StoryScoreCondition::trailing;
    case StoryBeatKind::post_match:
        return cond == StoryScoreCondition::victory ||
               cond == StoryScoreCondition::narrow_win ||
               cond == StoryScoreCondition::defeat_retry;
    }
    return false;
}

std::string make_beat_id(std::uint8_t stage, StoryBeatKind kind, StoryScoreCondition cond) {
    std::string id = "stage_";
    if (stage < 10u) {
        id.push_back('0');
    }
    id += std::to_string(static_cast<unsigned>(stage));
    id.push_back('_');
    id += to_string(kind);
    if (cond != StoryScoreCondition::any) {
        id.push_back('_');
        id += to_string(cond);
    }
    return id;
}

std::vector<CampaignStageStory> build_default_catalog() {
    std::vector<CampaignStageStory> stages;
    stages.reserve(kTotalCampaignStoryStages);

    for (const auto& seed : kStageSeeds) {
        CampaignStageStory stage_story{};
        stage_story.stage = seed.stage;
        stage_story.arc = seed.arc;
        stage_story.opponent_team_id = static_cast<std::uint8_t>(seed.stage + 2u);
        stage_story.arc_title = to_story_text(kArcTitles[static_cast<std::size_t>(seed.arc)]);
        stage_story.stage_title = to_story_text(seed.stage_title);
        stage_story.opponent_name = to_story_text(seed.opponent_name);
        stage_story.rival_ace_id = seed.rival_ace_id;

        const SpeakerSeed* cue_speaker = find_speaker_seed(seed.rival_special_cue.speaker_id);
        if (!cue_speaker) {
            throw std::invalid_argument("Unknown speaker_id in rival_special_cue seed");
        }
        stage_story.rival_special_cue.cue_id = seed.rival_special_cue.cue_id;
        stage_story.rival_special_cue.trigger_move_key = seed.rival_special_cue.trigger_move_key;
        stage_story.rival_special_cue.speaker_id = seed.rival_special_cue.speaker_id;
        stage_story.rival_special_cue.speaker_name = to_story_text(cue_speaker->name);
        stage_story.rival_special_cue.portrait_expression = seed.rival_special_cue.expression;
        stage_story.rival_special_cue.caption = to_story_text(seed.rival_special_cue.caption);

        stage_story.beats.reserve(seed.beats.size());
        for (const auto& bseed : seed.beats) {
            const SpeakerSeed* speaker = find_speaker_seed(bseed.speaker_id);
            if (!speaker) {
                throw std::invalid_argument("Unknown speaker_id in story catalog seed");
            }
            CampaignStoryBeat beat{};
            beat.beat_id = make_beat_id(seed.stage, bseed.kind, bseed.score_condition);
            beat.kind = bseed.kind;
            beat.score_condition = bseed.score_condition;
            beat.speaker_id = bseed.speaker_id;
            beat.speaker_name = to_story_text(speaker->name);
            beat.portrait_expression = bseed.expression;
            beat.text = to_story_text(bseed.text);
            stage_story.beats.push_back(std::move(beat));
        }

        stages.push_back(std::move(stage_story));
    }

    validate_campaign_story_catalog(stages);
    return stages;
}

void append_json_escaped(std::string& out, std::string_view text) {
    out.push_back('"');
    for (unsigned char ch : text) {
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (ch < 0x20u) {
                static constexpr char kHex[] = "0123456789abcdef";
                out += "\\u00";
                out.push_back(kHex[(ch >> 4u) & 0x0Fu]);
                out.push_back(kHex[ch & 0x0Fu]);
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
}

void append_json_trilingual(std::string& out, const CampaignStoryText& text) {
    out += "{\"en\":";
    append_json_escaped(out, text.en);
    out += ",\"ar\":";
    append_json_escaped(out, text.ar);
    out += ",\"ja\":";
    append_json_escaped(out, text.ja);
    out.push_back('}');
}

} // namespace

CampaignStoryArc campaign_arc_for_stage(std::uint8_t stage) {
    if (!is_valid_campaign_stage(stage)) {
        throw std::invalid_argument("Campaign stage must be in 1..34");
    }
    if (stage <= 6u) {
        return CampaignStoryArc::sao_paulo;
    }
    if (stage <= 15u) {
        return CampaignStoryArc::japan_youth;
    }
    return CampaignStoryArc::world_youth;
}

StoryScoreCondition resolve_story_score_condition(
    StoryBeatKind kind,
    std::uint8_t home_goals,
    std::uint8_t away_goals,
    bool home_won_shootout) noexcept {
    switch (kind) {
    case StoryBeatKind::pre_match:
    case StoryBeatKind::rival_showdown:
        return StoryScoreCondition::any;
    case StoryBeatKind::halftime:
        if (home_goals > away_goals) {
            return StoryScoreCondition::leading;
        }
        if (home_goals == away_goals) {
            return StoryScoreCondition::tied;
        }
        return StoryScoreCondition::trailing;
    case StoryBeatKind::post_match:
        if (home_goals > away_goals) {
            return (home_goals - away_goals == 1u)
                ? StoryScoreCondition::narrow_win
                : StoryScoreCondition::victory;
        }
        if (home_goals == away_goals) {
            return home_won_shootout
                ? StoryScoreCondition::narrow_win
                : StoryScoreCondition::defeat_retry;
        }
        return StoryScoreCondition::defeat_retry;
    }
    return StoryScoreCondition::any;
}

std::string_view to_string(CampaignStoryArc arc) noexcept {
    switch (arc) {
    case CampaignStoryArc::sao_paulo: return "sao_paulo";
    case CampaignStoryArc::japan_youth: return "japan_youth";
    case CampaignStoryArc::world_youth: return "world_youth";
    }
    return "sao_paulo";
}

std::string_view to_string(StoryBeatKind kind) noexcept {
    switch (kind) {
    case StoryBeatKind::pre_match: return "pre_match";
    case StoryBeatKind::halftime: return "halftime";
    case StoryBeatKind::rival_showdown: return "rival_showdown";
    case StoryBeatKind::post_match: return "post_match";
    }
    return "pre_match";
}

std::string_view to_string(StoryScoreCondition condition) noexcept {
    switch (condition) {
    case StoryScoreCondition::any: return "any";
    case StoryScoreCondition::leading: return "leading";
    case StoryScoreCondition::tied: return "tied";
    case StoryScoreCondition::trailing: return "trailing";
    case StoryScoreCondition::victory: return "victory";
    case StoryScoreCondition::narrow_win: return "narrow_win";
    case StoryScoreCondition::defeat_retry: return "defeat_retry";
    }
    return "any";
}

std::string_view to_string(StoryPortraitExpression expression) noexcept {
    switch (expression) {
    case StoryPortraitExpression::neutral: return "neutral";
    case StoryPortraitExpression::determined: return "determined";
    case StoryPortraitExpression::shocked: return "shocked";
    case StoryPortraitExpression::shouting: return "shouting";
    case StoryPortraitExpression::smiling: return "smiling";
    case StoryPortraitExpression::exhausted: return "exhausted";
    }
    return "neutral";
}

std::optional<CampaignStoryArc> parse_campaign_story_arc(std::string_view text) noexcept {
    if (text == "sao_paulo") return CampaignStoryArc::sao_paulo;
    if (text == "japan_youth") return CampaignStoryArc::japan_youth;
    if (text == "world_youth") return CampaignStoryArc::world_youth;
    return std::nullopt;
}

std::optional<StoryBeatKind> parse_story_beat_kind(std::string_view text) noexcept {
    if (text == "pre_match") return StoryBeatKind::pre_match;
    if (text == "halftime") return StoryBeatKind::halftime;
    if (text == "rival_showdown") return StoryBeatKind::rival_showdown;
    if (text == "post_match") return StoryBeatKind::post_match;
    return std::nullopt;
}

std::optional<StoryScoreCondition> parse_story_score_condition(std::string_view text) noexcept {
    if (text == "any") return StoryScoreCondition::any;
    if (text == "leading") return StoryScoreCondition::leading;
    if (text == "tied") return StoryScoreCondition::tied;
    if (text == "trailing") return StoryScoreCondition::trailing;
    if (text == "victory") return StoryScoreCondition::victory;
    if (text == "narrow_win") return StoryScoreCondition::narrow_win;
    if (text == "defeat_retry") return StoryScoreCondition::defeat_retry;
    return std::nullopt;
}

std::optional<StoryPortraitExpression> parse_story_portrait_expression(std::string_view text) noexcept {
    if (text == "neutral") return StoryPortraitExpression::neutral;
    if (text == "determined") return StoryPortraitExpression::determined;
    if (text == "shocked") return StoryPortraitExpression::shocked;
    if (text == "shouting") return StoryPortraitExpression::shouting;
    if (text == "smiling") return StoryPortraitExpression::smiling;
    if (text == "exhausted") return StoryPortraitExpression::exhausted;
    return std::nullopt;
}

std::string_view localized_story_text(const CampaignStoryText& text, ClassicLanguage language) noexcept {
    switch (language) {
    case ClassicLanguage::arabic: return text.ar;
    case ClassicLanguage::japanese: return text.ja;
    case ClassicLanguage::english:
    default:
        return text.en;
    }
}

std::size_t measure_story_display_columns(std::string_view utf8) {
    std::vector<char32_t> scalars;
    if (!decode_utf8_scalars_checked(utf8, scalars)) {
        throw std::invalid_argument("Invalid UTF-8 string in measure_story_display_columns");
    }
    return count_display_columns(scalars);
}

const std::vector<CampaignStageStory>& classic_campaign_story_catalog() {
    static const std::vector<CampaignStageStory> kCatalog = build_default_catalog();
    return kCatalog;
}

const CampaignStageStory& get_campaign_stage_story(std::uint8_t stage) {
    if (!is_valid_campaign_stage(stage)) {
        throw std::invalid_argument("Campaign stage must be in 1..34");
    }
    return classic_campaign_story_catalog()[static_cast<std::size_t>(stage - 1u)];
}

const CampaignStageStory* find_campaign_stage_story(std::uint8_t stage) noexcept {
    if (!is_valid_campaign_stage(stage)) {
        return nullptr;
    }
    try {
        return &classic_campaign_story_catalog()[static_cast<std::size_t>(stage - 1u)];
    } catch (...) {
        return nullptr;
    }
}

const CampaignRivalSpecialCue& get_rival_special_cue(std::uint8_t stage) {
    return get_campaign_stage_story(stage).rival_special_cue;
}

const CampaignRivalSpecialCue* find_rival_special_cue(std::uint8_t stage) noexcept {
    const auto* st = find_campaign_stage_story(stage);
    return st ? &st->rival_special_cue : nullptr;
}

std::vector<CampaignStoryBeat> query_campaign_story_beats(
    std::uint8_t stage,
    std::optional<StoryBeatKind> kind,
    std::optional<StoryScoreCondition> condition) {
    const auto& st = get_campaign_stage_story(stage);
    std::vector<CampaignStoryBeat> out;
    for (const auto& beat : st.beats) {
        if (kind.has_value() && beat.kind != *kind) {
            continue;
        }
        if (condition.has_value() && beat.score_condition != *condition) {
            continue;
        }
        out.push_back(beat);
    }
    return out;
}

const CampaignStoryBeat* find_campaign_story_beat(
    std::uint8_t stage,
    StoryBeatKind kind) noexcept {
    StoryScoreCondition preferred = StoryScoreCondition::any;
    if (kind == StoryBeatKind::halftime) {
        preferred = StoryScoreCondition::tied;
    } else if (kind == StoryBeatKind::post_match) {
        preferred = StoryScoreCondition::victory;
    }
    if (const auto* match = find_campaign_story_beat(stage, kind, preferred)) {
        return match;
    }
    const auto* st = find_campaign_stage_story(stage);
    if (!st) {
        return nullptr;
    }
    for (const auto& beat : st->beats) {
        if (beat.kind == kind) {
            return &beat;
        }
    }
    return nullptr;
}

const CampaignStoryBeat* find_campaign_story_beat(
    std::uint8_t stage,
    StoryBeatKind kind,
    StoryScoreCondition condition) noexcept {
    const auto* st = find_campaign_stage_story(stage);
    if (!st) {
        return nullptr;
    }
    for (const auto& beat : st->beats) {
        if (beat.kind == kind && beat.score_condition == condition) {
            return &beat;
        }
    }
    return nullptr;
}

const CampaignStoryBeat& resolve_campaign_story_beat(
    std::uint8_t stage,
    StoryBeatKind kind,
    std::uint8_t home_goals,
    std::uint8_t away_goals,
    bool home_won_shootout) {
    const auto& st = get_campaign_stage_story(stage);
    const StoryScoreCondition cond = resolve_story_score_condition(
        kind, home_goals, away_goals, home_won_shootout);
    for (const auto& beat : st.beats) {
        if (beat.kind == kind && beat.score_condition == cond) {
            return beat;
        }
    }
    throw std::invalid_argument("Resolved campaign story beat missing from stage catalog");
}

const CampaignStoryBeat& resolve_campaign_story_beat(const CampaignStoryMatchContext& context) {
    return resolve_campaign_story_beat(
        context.stage,
        context.kind,
        context.home_goals,
        context.away_goals,
        context.home_won_shootout);
}

std::vector<const CampaignStageStory*> query_campaign_stages_by_arc(CampaignStoryArc arc) {
    std::vector<const CampaignStageStory*> out;
    for (const auto& st : classic_campaign_story_catalog()) {
        if (st.arc == arc) {
            out.push_back(&st);
        }
    }
    return out;
}

std::vector<CampaignStoryBeat> query_campaign_beats_by_speaker(std::string_view speaker_id) {
    std::vector<CampaignStoryBeat> out;
    if (speaker_id.empty()) {
        return out;
    }
    for (const auto& st : classic_campaign_story_catalog()) {
        for (const auto& beat : st.beats) {
            if (beat.speaker_id == speaker_id) {
                out.push_back(beat);
            }
        }
    }
    return out;
}

void validate_campaign_story_catalog(const std::vector<CampaignStageStory>& stages) {
    if (stages.size() != kTotalCampaignStoryStages) {
        throw std::invalid_argument("Campaign story catalog must contain exactly 34 stages");
    }

    static constexpr std::array<std::pair<StoryBeatKind, StoryScoreCondition>, 8> kRequiredSlots{{
        {StoryBeatKind::pre_match, StoryScoreCondition::any},
        {StoryBeatKind::halftime, StoryScoreCondition::leading},
        {StoryBeatKind::halftime, StoryScoreCondition::tied},
        {StoryBeatKind::halftime, StoryScoreCondition::trailing},
        {StoryBeatKind::rival_showdown, StoryScoreCondition::any},
        {StoryBeatKind::post_match, StoryScoreCondition::victory},
        {StoryBeatKind::post_match, StoryScoreCondition::narrow_win},
        {StoryBeatKind::post_match, StoryScoreCondition::defeat_retry},
    }};

    std::unordered_set<std::string> seen_beat_ids;
    std::unordered_set<std::string> seen_cue_ids;
    std::array<bool, 6> seen_expressions{};

    for (std::size_t idx = 0u; idx < kTotalCampaignStoryStages; ++idx) {
        const auto expected_stage = static_cast<std::uint8_t>(idx + 1u);
        const auto& st = stages[idx];
        if (st.stage != expected_stage) {
            throw std::invalid_argument("Campaign story stages must be numbered sequentially 1..34");
        }
        if (st.arc != campaign_arc_for_stage(expected_stage)) {
            throw std::invalid_argument("Campaign story stage arc does not match stage range");
        }
        if (st.opponent_team_id != static_cast<std::uint8_t>(expected_stage + 2u)) {
            throw std::invalid_argument("Campaign story opponent_team_id must equal stage + 2");
        }
        if (st.rival_ace_id.empty()) {
            throw std::invalid_argument("Campaign story rival_ace_id must not be empty");
        }

        const std::string stage_ctx = "stage_" + std::to_string(expected_stage);
        validate_trilingual_field(st.arc_title, stage_ctx + ".arc_title", kMaxStoryTitleDisplayColumns);
        validate_trilingual_field(st.stage_title, stage_ctx + ".stage_title", kMaxStoryTitleDisplayColumns);
        validate_trilingual_field(st.opponent_name, stage_ctx + ".opponent_name", kMaxStoryTitleDisplayColumns);

        const auto& cue = st.rival_special_cue;
        if (cue.cue_id.empty()) {
            throw std::invalid_argument(stage_ctx + ": rival_special_cue.cue_id must not be empty");
        }
        if (!seen_cue_ids.insert(cue.cue_id).second) {
            throw std::invalid_argument(stage_ctx + ": duplicate cue_id " + cue.cue_id);
        }
        if (cue.trigger_move_key.empty()) {
            throw std::invalid_argument(stage_ctx + ": rival_special_cue.trigger_move_key must not be empty");
        }
        if (cue.speaker_id.empty()) {
            throw std::invalid_argument(stage_ctx + ": rival_special_cue.speaker_id must not be empty");
        }
        if (static_cast<unsigned>(cue.portrait_expression) >= 6u) {
            throw std::invalid_argument(stage_ctx + ": invalid rival_special_cue.portrait_expression");
        }
        seen_expressions[static_cast<unsigned>(cue.portrait_expression)] = true;
        validate_trilingual_field(cue.speaker_name, cue.cue_id + ".speaker_name", kMaxStoryTitleDisplayColumns);
        validate_trilingual_field(cue.caption, cue.cue_id + ".caption", kMaxSpecialCueDisplayColumns);

        if (st.beats.empty()) {
            throw std::invalid_argument(stage_ctx + ": stage must have beats");
        }

        std::array<bool, 8> seen_slots{};
        for (const auto& beat : st.beats) {
            if (beat.beat_id.empty()) {
                throw std::invalid_argument(stage_ctx + ": beat_id must not be empty");
            }
            if (!seen_beat_ids.insert(beat.beat_id).second) {
                throw std::invalid_argument(stage_ctx + ": duplicate beat_id " + beat.beat_id);
            }
            if (beat.speaker_id.empty()) {
                throw std::invalid_argument(stage_ctx + ": speaker_id must not be empty");
            }
            const auto expr_idx = static_cast<unsigned>(beat.portrait_expression);
            if (expr_idx >= 6u) {
                throw std::invalid_argument(stage_ctx + ": invalid portrait_expression");
            }
            seen_expressions[expr_idx] = true;

            if (!is_valid_kind_condition_pair(beat.kind, beat.score_condition)) {
                throw std::invalid_argument(beat.beat_id + ": invalid kind/score_condition combination");
            }
            bool matched_slot = false;
            for (std::size_t s = 0u; s < kRequiredSlots.size(); ++s) {
                if (kRequiredSlots[s].first == beat.kind &&
                    kRequiredSlots[s].second == beat.score_condition) {
                    if (seen_slots[s]) {
                        throw std::invalid_argument(beat.beat_id + ": duplicate kind/score_condition slot");
                    }
                    seen_slots[s] = true;
                    matched_slot = true;
                    break;
                }
            }
            if (!matched_slot) {
                throw std::invalid_argument(beat.beat_id + ": unrecognized beat slot");
            }

            validate_trilingual_field(beat.speaker_name, beat.beat_id + ".speaker_name", kMaxStoryTitleDisplayColumns);
            validate_trilingual_field(beat.text, beat.beat_id + ".text", kMaxStoryBeatDisplayColumns);
        }

        for (std::size_t s = 0u; s < seen_slots.size(); ++s) {
            if (!seen_slots[s]) {
                throw std::invalid_argument(stage_ctx + ": missing required conditional beat slot");
            }
        }
    }

    for (bool used : seen_expressions) {
        if (!used) {
            throw std::invalid_argument("Campaign story catalog must exercise all 6 portrait expressions");
        }
    }
}

std::string export_campaign_story_catalog_json() {
    return export_campaign_story_catalog_json(classic_campaign_story_catalog());
}

std::string export_campaign_story_catalog_json(const std::vector<CampaignStageStory>& stages) {
    validate_campaign_story_catalog(stages);

    std::string out;
    out.reserve(131072u);
    out += "{\"schema_version\":2,\"catalog_id\":\"classic_campaign_story_34_stages\",\"total_stages\":34,\"stages\":[";

    for (std::size_t i = 0u; i < stages.size(); ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const auto& st = stages[i];
        out += "{\"stage\":";
        out += std::to_string(static_cast<unsigned>(st.stage));
        out += ",\"arc\":";
        append_json_escaped(out, to_string(st.arc));
        out += ",\"opponent_team_id\":";
        out += std::to_string(static_cast<unsigned>(st.opponent_team_id));
        out += ",\"rival_ace_id\":";
        append_json_escaped(out, st.rival_ace_id);
        out += ",\"arc_title\":";
        append_json_trilingual(out, st.arc_title);
        out += ",\"stage_title\":";
        append_json_trilingual(out, st.stage_title);
        out += ",\"opponent_name\":";
        append_json_trilingual(out, st.opponent_name);

        const auto& cue = st.rival_special_cue;
        out += ",\"rival_special_cue\":{\"cue_id\":";
        append_json_escaped(out, cue.cue_id);
        out += ",\"trigger_move_key\":";
        append_json_escaped(out, cue.trigger_move_key);
        out += ",\"speaker_id\":";
        append_json_escaped(out, cue.speaker_id);
        out += ",\"speaker_name\":";
        append_json_trilingual(out, cue.speaker_name);
        out += ",\"portrait_expression\":";
        append_json_escaped(out, to_string(cue.portrait_expression));
        out += ",\"caption\":";
        append_json_trilingual(out, cue.caption);
        out += "},\"beats\":[";

        for (std::size_t b = 0u; b < st.beats.size(); ++b) {
            if (b > 0u) {
                out.push_back(',');
            }
            const auto& beat = st.beats[b];
            out += "{\"beat_id\":";
            append_json_escaped(out, beat.beat_id);
            out += ",\"kind\":";
            append_json_escaped(out, to_string(beat.kind));
            out += ",\"score_condition\":";
            append_json_escaped(out, to_string(beat.score_condition));
            out += ",\"speaker_id\":";
            append_json_escaped(out, beat.speaker_id);
            out += ",\"speaker_name\":";
            append_json_trilingual(out, beat.speaker_name);
            out += ",\"portrait_expression\":";
            append_json_escaped(out, to_string(beat.portrait_expression));
            out += ",\"text\":";
            append_json_trilingual(out, beat.text);
            out.push_back('}');
        }

        out += "]}";
    }

    out += "]}";
    return out;
}

} // namespace captain
