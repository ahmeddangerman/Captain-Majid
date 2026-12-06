#include "captain/classic_campaign_story_catalog.hpp"

#include <array>
#include <cctype>
#include <sstream>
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
    const char* speaker_id;
    StoryPortraitExpression expression;
    TextLiteral text;
};

struct StageSeed {
    std::uint8_t stage;
    CampaignStoryArc arc;
    TextLiteral stage_title;
    TextLiteral opponent_name;
    const char* rival_ace_id;
    std::array<BeatSeed, 4> beats;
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
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "My first official match for São Paulo begins now. Let us win the Rio Cup!",
                "تبدأ الآن أولى مبارياتي الرسمية مع ساو باولو. لننطلق نحو لقب كأس ريو!",
                "サンパウロでの公式戦がいよいよ始まる。リオカップを勝ち取ろう！"
            }},
            {StoryBeatKind::halftime, "roberto", StoryPortraitExpression::neutral, {
                "Stay calm, Tsubasa. Link up with the wingers and save stamina for the second half.",
                "حافظ على هدوئك يا تسوباسا. تعاون مع الأجنحة وادخر لياقتك للشوط الثاني.",
                "落ち着け、翼。サイドと連携して後半へガッツを残すんだ。"
            }},
            {StoryBeatKind::rival_showdown, "ribeiro", StoryPortraitExpression::shouting, {
                "So this is São Paulo's new #10! We will shut your Drive Shot down right here!",
                "إذن هذا هو صاحب القميص رقم \u206610\u2069 الجديد لساو باولو! سنوقف تسديدتك اللولبية هنا!",
                "こいつがサンパウロの新10番か！ドライブシュートはここで止めてみせる！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "Our first victory in Brazil! Every pass felt sharper under the Rio sun.",
                "أول انتصار لنا في البرازيل! كل تمريرة أصبحت أكثر دقة تحت شمس ريو.",
                "ブラジルでの初勝利だ！リオの空の下でパスがどんどん繋がっていく。"
            }}
        }}
    },
    {
        2u, CampaignStoryArc::sao_paulo,
        {"Stage 2: Midfield Clash", "المرحلة \u20662\u2069: صراع خط الوسط", "第2戦・中盤の攻防"},
        {"Corinthians", "كورينثيانز", "コリンチャンス"},
        "satrustegui",
        {{
            {StoryBeatKind::pre_match, "roberto", StoryPortraitExpression::determined, {
                "Corinthians packs the center circle around Satrustegui. Move the ball quickly.",
                "يضغط كورينثيانز في وسط الملعب حول ساتروستيغي. مرر الكرة بسرعة.",
                "コリンチャンスはサトルステギを中心に中盤を固めてくる。素早く回せ。"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::exhausted, {
                "Their pressing drains our legs fast. We need clean one-twos through the flanks.",
                "ضغطهم يستنزف طاقتنا بسرعة. نحتاج إلى تمريرات ثنائية متقنة عبر الأطراف.",
                "激しいプレスで体力を削られるな。サイドからのワンツーで打開しよう。"
            }},
            {StoryBeatKind::rival_showdown, "satrustegui", StoryPortraitExpression::shouting, {
                "Try stopping my Dynamite Header from inside the penalty area!",
                "حاولوا إيقاف رأسيتي المتفجرة من داخل منطقة الجزاء!",
                "ペナルティエリアからのダイナマイトヘッドを止めてみろ！"
            }},
            {StoryBeatKind::post_match, "roberto", StoryPortraitExpression::smiling, {
                "Fine midfield composure. Keep refining that first-touch rhythm.",
                "انضباط رائع في خط الوسط. واصل تطوير إيقاع التمريرة الأولى.",
                "中盤の組み立てが冴えていたな。そのワンタッチのリズムを磨け。"
            }}
        }}
    },
    {
        3u, CampaignStoryArc::sao_paulo,
        {"Stage 3: Iron Backline", "المرحلة \u20663\u2069: الجدار الدفاعي الصلب", "第3戦・鉄壁の守備網"},
        {"Grêmio", "غريميو", "グレミオ"},
        "da_silva",
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "Grêmio's defense hasn't conceded easily all tournament. Time to test our attack!",
                "دفاع غريميو لم يستقبل أهدافاً بسهولة طوال البطولة. حان وقت اختبار هجومنا!",
                "グレミオの堅守は手強い。今の俺たちの攻撃がどこまで通用するか試そう！"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::shocked, {
                "They blocked my Drive Shot right off the boot! We must drag their center-backs wide.",
                "لقد صدوا تسديدتي اللولبية فور انطلاقها! يجب أن نسحب قلبي الدفاع نحو الأطراف.",
                "ドライブシュートを至近距離でブロックされた！相手のCBを外へ引き出さないと。"
            }},
            {StoryBeatKind::rival_showdown, "da_silva", StoryPortraitExpression::determined, {
                "Nobody crosses Grêmio's penalty line untouched, São Paulo!",
                "لن يعبر أحد خط دفاع غريميو دون قتال يا ساو باولو!",
                "グレミオのペナルティラインは誰にも越えさせないぞ、サンパウロ！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::exhausted, {
                "What a bruising match... Every muscle aches, yet we broke through to the last four!",
                "يا لها من مواجهة شاقة... لكننا شققنا طريقنا إلى نصف النهائي!",
                "厳しい戦いだった……体は重いけど、これでベスト4進出だ！"
            }}
        }}
    },
    {
        4u, CampaignStoryArc::sao_paulo,
        {"Stage 4: Counterattack Storm", "المرحلة \u20664\u2069: عاصفة الهجمات المرتدة", "第4戦・電撃カウンター"},
        {"Palmeiras", "بالميراس", "パルメイラス"},
        "toninho",
        {{
            {StoryBeatKind::pre_match, "roberto", StoryPortraitExpression::neutral, {
                "Watch Toninho's long-range Drive Shot and Palmeiras's rapid wing transitions.",
                "راقب تسديدة تونينيو البعيدة وتحولات بالميراس السريعة على الأجنحة.",
                "トニーニョのロングドライブと両翼の速攻を警戒しろ。"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::determined, {
                "Keep our fullbacks balanced so their counters can't catch us out of position.",
                "لنحافظ على توازن الأظهرة حتى لا تفاجئنا هجماتهم المرتدة.",
                "サイドバックの戻りを徹底して、カウンターの隙を消そう。"
            }},
            {StoryBeatKind::rival_showdown, "toninho", StoryPortraitExpression::shouting, {
                "You aren't the only one with a dipping Drive Shot, Tsubasa!",
                "لست الوحيد الذي يتقن التسديدة اللولبية الهابطة يا تسوباسا!",
                "ドライブシュートはお前だけの武器じゃないぞ、翼！"
            }},
            {StoryBeatKind::post_match, "roberto", StoryPortraitExpression::smiling, {
                "Clean defensive reading and decisive finishing. One step closer to Flamengo.",
                "قراءة دفاعية ذكية وإنهاء حاسم. خطوة أقرب نحو مواجهة فلامنغو.",
                "守備の読みと決定力が噛み合ったな。決勝への道が見えてきた。"
            }}
        }}
    },
    {
        5u, CampaignStoryArc::sao_paulo,
        {"Stage 5: Rio Cup Semifinal", "المرحلة \u20665\u2069: نصف نهائي كأس ريو", "第5戦・リオカップ準決勝"},
        {"Santos", "سانتوس", "サントス"},
        "zagallo",
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "Semifinal against Santos! Only one victory separates us from the Maracanã final.",
                "نصف النهائي أمام سانتوس! فوز واحد فقط يفصلنا عن نهائي ماراكانا.",
                "準決勝はサントス戦！この一勝でマラカナンの決勝へ辿り着く！"
            }},
            {StoryBeatKind::halftime, "roberto", StoryPortraitExpression::shouting, {
                "Push the pace in the second half! Force Santos onto the back foot!",
                "ارفعوا الإيقاع في الشوط الثاني! أجبروا سانتوس على التراجع للدفاع!",
                "後半はさらにテンポを上げろ！サントスを自陣に押し込め！"
            }},
            {StoryBeatKind::rival_showdown, "zagallo", StoryPortraitExpression::determined, {
                "Taste the power of Santos's Double Eel Cannon!",
                "تذوقوا قوة مدفع سانتوس المزدوج!",
                "サントス伝統の攻撃、ダブルイール砲を受けてみろ！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "We made it to the Rio Cup Final! Now Carlos Santana awaits us!",
                "لقد بلغنا نهائي كأس ريو! الآن ينتظرنا كارلوس سانتانا!",
                "やった、リオカップ決勝進出だ！待っていろ、カルロス・サンターナ！"
            }}
        }}
    },
    {
        6u, CampaignStoryArc::sao_paulo,
        {"Stage 6: Rio Cup Final", "المرحلة \u20666\u2069: نهائي كأس ريو", "第6戦・リオカップ決勝"},
        {"Flamengo", "فلامنغو", "フラメンゴ"},
        "santana",
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "The Rio Cup Final against Flamengo! Let us settle this duel with Carlos Santana!",
                "نهائي كأس ريو أمام فلامنغو! لنحسم هذا التحدي أمام كارلوس سانتانا!",
                "リオカップ決勝、対フラメンゴ戦！カルロス・サンターナとの決着をつける時だ！"
            }},
            {StoryBeatKind::halftime, "roberto", StoryPortraitExpression::shocked, {
                "Santana's precision is unreal! Tsubasa, unleash everything you trained for in Brazil!",
                "دقة سانتانا مذهلة! تسوباسا، أطلق كل ما تدربت عليه في البرازيل!",
                "サンターナの精度は凄まじい……翼、ブラジルで磨いた全てを解き放て！"
            }},
            {StoryBeatKind::rival_showdown, "santana", StoryPortraitExpression::determined, {
                "Football is pure calculation. Your emotion cannot stop my Mirage Shot!",
                "كرة القدم حسابات دقيقة، وحماسك لن يوقف تسديدة السراب الخاصة بي!",
                "サッカーは計算だ。お前の情熱程度で僕のミラージュシュートは止められない！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "Rio Cup Champions! Look, Santana—football truly is our friend!",
                "أبطال كأس ريو! انظر يا سانتانا، كرة القدم حقاً صديقتنا!",
                "リオカップ優勝！見たかサンターナ、サッカーは俺たちの友達なんだ！"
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
        {{
            {StoryBeatKind::pre_match, "misaki", StoryPortraitExpression::determined, {
                "Tsubasa is fighting in Brazil, so Nankatsu must prove we can carry Japan on our own!",
                "تسوباسا يقاتل في البرازيل، وعلينا في نانكاتسو إثبات قدرتنا على حمل الراية!",
                "翼くんがブラジルで戦っている間、南葛の力は俺たちが守ってみせる！"
            }},
            {StoryBeatKind::halftime, "ishizaki", StoryPortraitExpression::exhausted, {
                "Ugh, Jito hits like a freight train! My ribs are bruised just blocking him!",
                "آه، اصطدام جيتو كالجدار المتحرك! بالكاد صمدنا في الشوط الأول!",
                "うわっ、次藤のタックル重すぎるだろ！前半だけでボロボロだぜ！"
            }},
            {StoryBeatKind::rival_showdown, "jito", StoryPortraitExpression::shouting, {
                "Without Ozora, Nankatsu won't get past my Power Defense!",
                "من دون أوزورا، لن تعبر نانكاتسو خط دفاعي القوي!",
                "大空がいねえ南葛なんぞ、俺のパワーディフェンスで吹き飛ばしてやるたい！"
            }},
            {StoryBeatKind::post_match, "misaki", StoryPortraitExpression::smiling, {
                "Quick passing beat brute strength! Well fought, everyone!",
                "التمرير السريع تفوق على القوة البدنية! أحسنتم جميعاً!",
                "スピードとパスワークが勝利を呼んだ！みんなよく頑張った！"
            }}
        }}
    },
    {
        8u, CampaignStoryArc::japan_youth,
        {"Stage 8: Skylab Duel", "المرحلة \u20668\u2069: تحدي الإعصار الجوي", "第8戦・空中戦スカイラブ"},
        {"Akita Shoko", "أكيتا التجارية", "秋田商工"},
        "tachibana_kazuo",
        {{
            {StoryBeatKind::pre_match, "ishizaki", StoryPortraitExpression::shocked, {
                "Watch the skies! The Tachibana twins are ready to launch the Skylab Hurricane!",
                "راقبوا السماء! الشقيقان تاتشيبانا يستعدان لإطلاق إعصار سكاي لاب!",
                "上空を警戒しろ！立花兄弟がスカイラブハリケーンを狙ってるぞ！"
            }},
            {StoryBeatKind::halftime, "misaki", StoryPortraitExpression::determined, {
                "Mark their crossing lanes tight so they never get space near our box.",
                "أغلقوا مسارات العرضيات بإحكام حتى لا يجدوا مساحة قرب منطقتنا.",
                "ゴール前で飛ばせないよう、クロスの出どころを徹底して潰そう。"
            }},
            {StoryBeatKind::rival_showdown, "tachibana_kazuo", StoryPortraitExpression::shouting, {
                "Here we fly, Masao! Nothing beats our twin aerial combination!",
                "لننطلق في الهواء يا ماساو! لا شيء يوقف ثنائيتنا الجوية!",
                "いくぞ政夫！俺たち双子の空中殺法を受けてみろ！"
            }},
            {StoryBeatKind::post_match, "ishizaki", StoryPortraitExpression::smiling, {
                "We grounded the Skylab attack! On to the quarterfinals!",
                "أبطلنا الهجوم الجوي بنجاح! إلى ربع النهائي!",
                "スカイラブを封じ込めたぞ！これで準々決勝進出だ！"
            }}
        }}
    },
    {
        9u, CampaignStoryArc::japan_youth,
        {"Stage 9: Razor Wing Battle", "المرحلة \u20669\u2069: معركة الجناح القاطع", "第9戦・カミソリとの対決"},
        {"Tatsunami High", "ثانوية تاتسونامي", "立浪高校"},
        "soda",
        {{
            {StoryBeatKind::pre_match, "misaki", StoryPortraitExpression::determined, {
                "Makoto Soda's Razor Shot curves violently late. Keep our defenders alert!",
                "تسديدة ماكوتو سودا الحادة تنحرف بقوة في اللحظة الأخيرة. انتبهوا!",
                "早田誠のカミソリシュートは鋭く曲がる。最後まで目を離すな！"
            }},
            {StoryBeatKind::halftime, "morisaki", StoryPortraitExpression::shocked, {
                "That spin fooled my eyes! I have to track the ball's curve until the final inch.",
                "دوران الكرة كاد يخدعني! يجب أن أراقب انحناءها حتى اللحظة الأخيرة.",
                "あの曲がり方は読めなかった！最後の瞬間まで球筋を見極めないと！"
            }},
            {StoryBeatKind::rival_showdown, "soda", StoryPortraitExpression::determined, {
                "Try getting past my Razor Tackle, Nankatsu #11!",
                "حاول تجاوز زحلقتي الحادة أيها الرقم \u206611\u2069!",
                "南葛の11番、俺のカミソリタックルをかわしてみせろ！"
            }},
            {StoryBeatKind::post_match, "misaki", StoryPortraitExpression::exhausted, {
                "Soda never gave up a single yard... What an intense quarterfinal.",
                "لم يتنازل سودا عن شبر واحد... يا له من ربع نهائي مشتعل.",
                "早田くんの執念は凄かった……ぎりぎりの勝負だったな。"
            }}
        }}
    },
    {
        10u, CampaignStoryArc::japan_youth,
        {"Stage 10: Field Prince Duel", "المرحلة \u206610\u2069: مواجهة أمير الملاعب", "第10戦・フィールドの貴公子"},
        {"Musashi High", "ثانوية موساشي", "武蔵高校"},
        "misugi",
        {{
            {StoryBeatKind::pre_match, "misaki", StoryPortraitExpression::neutral, {
                "Facing Jun Misugi is always a tactical chess match. Respect his offside trap.",
                "مواجهة جون ميسوغي دائماً معركة تكتيكية خالصة. احذروا مصيدة التسلل.",
                "三杉くんとの試合はいつも頭脳戦だ。オフサイドトラップに気をつけよう。"
            }},
            {StoryBeatKind::halftime, "misugi", StoryPortraitExpression::exhausted, {
                "My stamina is fading, but as captain I won't leave this pitch with regrets!",
                "لياقتي تتراجع، لكنني بصفتي قائداً لن أغادر هذا الملعب بندم!",
                "体力の限界が近い……でも、キャプテンとして悔いは残せない！"
            }},
            {StoryBeatKind::rival_showdown, "misugi", StoryPortraitExpression::determined, {
                "Show me Nankatsu's best play, Misaki—I am giving everything I have!",
                "أرني أفضل ما لدى نانكاتسو يا ميساكي، فأنا أبذل كل ما أملك!",
                "南葛の全力を見せてくれ、岬くん！俺も全力で応える！"
            }},
            {StoryBeatKind::post_match, "misaki", StoryPortraitExpression::smiling, {
                "Thank you for an unforgettable match, Misugi. Let us fight together for Japan soon!",
                "شكراً على مباراة لا تُنسى يا ميسوغي. سنقاتل معاً لأجل اليابان قريباً!",
                "素晴らしい試合をありがとう、三杉くん。次は同じ日本代表で戦おう！"
            }}
        }}
    },
    {
        11u, CampaignStoryArc::japan_youth,
        {"Stage 11: Northern Avalanche", "المرحلة \u206611\u2069: الانهيار الشمالي", "第11戦・雪国からの挑戦"},
        {"Furano High", "ثانوية فورانو", "ふらの高校"},
        "matsuyama",
        {{
            {StoryBeatKind::pre_match, "ishizaki", StoryPortraitExpression::determined, {
                "Semifinal against Matsuyama and Furano! Beware their synchronized Avalanche Attack!",
                "نصف النهائي أمام ماتسوياما وفورانو! احذروا هجومهم الجماعي المتلاحق!",
                "準決勝は松山率いるふらの高校！怒涛の雪崩攻撃に負けるな！"
            }},
            {StoryBeatKind::halftime, "matsuyama", StoryPortraitExpression::shouting, {
                "No one beats Furano in grit and teamwork! Keep pressing forward!",
                "لا أحد يتفوق على فورانو في العزيمة والعمل الجماعي! واصلوا التقدم!",
                "粘りとチームワークならふらのが一番だ！後半も攻め続けるぞ！"
            }},
            {StoryBeatKind::rival_showdown, "matsuyama", StoryPortraitExpression::determined, {
                "Take this—my Eagle Shot fired from deep midfield!",
                "استعدوا لهذه — تسديدة النسر من عمق وسط الملعب!",
                "受けてみろ！中盤からのイーグルショットだ！"
            }},
            {StoryBeatKind::post_match, "misaki", StoryPortraitExpression::smiling, {
                "Furano pushed us to our limit. Now only Toho stands in the final!",
                "دفعتنا فورانو إلى أقصى حدودنا. الآن لم يبق سوى توهو في النهائي!",
                "ふらのの団結力は凄かった。さあ、残るは決勝の東邦学園だ！"
            }}
        }}
    },
    {
        12u, CampaignStoryArc::japan_youth,
        {"Stage 12: High School Final", "المرحلة \u206612\u2069: نهائي بطولة المدارس", "第12戦・全国大会決勝"},
        {"Toho Academy", "أكاديمية توهو", "東邦学園"},
        "hyuga",
        {{
            {StoryBeatKind::pre_match, "hyuga", StoryPortraitExpression::shouting, {
                "This time Toho takes the High School crown cleanly! Come at me, Nankatsu!",
                "هذه المرة ستحسم توهو اللقب لصالحها بجدارة! تقدموا يا لاعبي نانكاتسو!",
                "今度こそ東邦が単独優勝を掴み取る！かかってこい、南葛！"
            }},
            {StoryBeatKind::halftime, "misaki", StoryPortraitExpression::exhausted, {
                "Wakashimazu guards the net and Hyuga's Tiger Shot shakes the goalposts...",
                "واكاشيمازو يحرس المرمى وتسديدة النمر لهيوغا تهز القائمين...",
                "若島津くんの守りと日向くんのタイガーショット……まさに死闘だ。"
            }},
            {StoryBeatKind::rival_showdown, "hyuga", StoryPortraitExpression::determined, {
                "Tear through the net! Neo Tiger Shot!!",
                "مزقي الشباك! تسديدة النمر المطورة!!",
                "ゴールを突き破れ！ネオタイガーショット！！"
            }},
            {StoryBeatKind::post_match, "hyuga", StoryPortraitExpression::neutral, {
                "Great match, Nankatsu. Wait for us on the world stage, Tsubasa!",
                "مباراة عظيمة يا نانكاتسو. انتظرنا على الساحة العالمية يا تسوباسا!",
                "いい勝負だったな、南葛。翼、世界の舞台で待っていろ！"
            }}
        }}
    },
    {
        13u, CampaignStoryArc::japan_youth,
        {"Stage 13: Japan Cup — Italian Shield", "المرحلة \u206613\u2069: كأس اليابان — الدرع الإيطالي", "第13戦・ジャパンカップ開幕"},
        {"AS Roma", "نادي روما", "ASローマ"},
        "ramcane",
        {{
            {StoryBeatKind::pre_match, "roberto", StoryPortraitExpression::determined, {
                "São Paulo enters the Japan Cup! First up is Italy's tactical club AS Roma.",
                "يبدأ ساو باولو مشواره في كأس اليابان أمام نادي روما الإيطالي المنظم!",
                "ジャパンカップ開幕！サンパウロの初戦はイタリアの戦術派ASローマだ。"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::neutral, {
                "Roma's zone defense closes fast. We need quick switches to pull them apart.",
                "دفاع المنطقة لدى روما ينغلق سريعاً. نحتاج إلى تمريرات عرضية لفتح الثغرات.",
                "ローマのゾーンディフェンスは隙がない。素早いサイドチェンジで揺さぶろう。"
            }},
            {StoryBeatKind::rival_showdown, "ramcane", StoryPortraitExpression::shouting, {
                "Italian tactical discipline will lock your Brazilian rhythm down!",
                "الانضباط التكتيكي الإيطالي سيوقف إيقاعكم البرازيلي تماماً!",
                "イタリアの戦術眼で、サンパウロのリズムを完全に封じてみせる！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "A clean victory back on Japanese soil! It feels great to play here again.",
                "انتصار رائع على أرض اليابان! كم يسعدني اللعب هنا مجدداً.",
                "日本のピッチでの勝利は格別だ！さあ、次へ進もう！"
            }}
        }}
    },
    {
        14u, CampaignStoryArc::japan_youth,
        {"Stage 14: Japan Cup — Panther Speed", "المرحلة \u206614\u2069: كأس اليابان — سرعة النمر", "第14戦・黒豹の疾走"},
        {"Club Uruguay", "نادي أوروغواي", "クラブ・ウルグアイ"},
        "victorino",
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "Ramon Victorino's breakaway speed can turn any turnover into a goal!",
                "انطلاقة رامون فيكتورينو السريعة تحول أي خطأ إلى هدف محقق!",
                "ビクトリーノの俊足は一瞬の隙も許さない。気を引き締めていこう！"
            }},
            {StoryBeatKind::halftime, "roberto", StoryPortraitExpression::shocked, {
                "He outran two markers in seconds! Keep a sweeper deep behind our line!",
                "تجاوز مدافعين في ثوانٍ! أبقوا مدافعاً متأخراً لحماية العمق!",
                "一瞬で二人のマークを置き去りにした！最終ラインのカバーを厚くしろ！"
            }},
            {StoryBeatKind::rival_showdown, "victorino", StoryPortraitExpression::shouting, {
                "Catch the South American Panther if you can!",
                "الحقوا بنمر أمريكا الجنوبية إن استطعتم!",
                "南米の黒豹のスピードに追いつけるかな！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::exhausted, {
                "Every sprint against Victorino takes everything out of you... What speed!",
                "كل سباق مع فيكتورينو يستهلك كل طاقتك... يا لها من سرعة!",
                "ビクトリーノとの走り合いは本当にキツい……凄いスピードだった！"
            }}
        }}
    },
    {
        15u, CampaignStoryArc::japan_youth,
        {"Stage 15: Japan Cup — SGGK Reunion", "المرحلة \u206615\u2069: كأس اليابان — لقاء الحارس الأسطوري", "第15戦・SGGKとの再会"},
        {"Hamburger SV", "نادي هامبورغ", "ハンブルガーSV"},
        "wakabayashi",
        {{
            {StoryBeatKind::pre_match, "wakabayashi", StoryPortraitExpression::determined, {
                "Welcome back to Japan, Tsubasa. Let us see if your shot can beat Germany's #1 keeper!",
                "أهلاً بعودتك إلى اليابان يا تسوباسا. لنرَ إن كانت تسديدتك تهزم الحارس رقم \u20661\u2069 في ألمانيا!",
                "おかえり、翼。ドイツで鍛えた俺の守りを破れるか試してみろ！"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::smiling, {
                "Genzo hasn't lost an ounce of sharpness! It feels thrilling to test him again.",
                "لم يفقد غينزو ذرة من براعته! مواجهته مجدداً تمنحني حماساً هائلاً.",
                "源三くんの反応は相変わらず凄いな！戦っていてワクワクするよ！"
            }},
            {StoryBeatKind::rival_showdown, "wakabayashi", StoryPortraitExpression::shouting, {
                "Outside the penalty box, no shot gets past Genzo Wakabayashi!",
                "من خارج منطقة الجزاء، لا تسديدة تعبر غينزو واكاباياشي!",
                "ペナルティエリアの外からのシュートは、この若林源三が全部止める！"
            }},
            {StoryBeatKind::post_match, "wakabayashi", StoryPortraitExpression::smiling, {
                "You never stop evolving, Tsubasa. Next time we stand on the same pitch as teammates!",
                "أنت لا تتوقف عن التطور يا تسوباسا. في المرة القادمة سنلعب في فريق واحد!",
                "相変わらず成長が早いな、翼。次は同じ日本代表のゴールを守ろうぜ！"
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
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "Before we unite for the World Youth Cup, São Paulo faces All-Japan Youth at full power!",
                "قبل أن نتحد لكأس شباب العالم، يواجه ساو باولو منتخب شباب اليابان بكامل قوته!",
                "ワールドユースへ挑む前に、サンパウロとして全日本ユースの力を確かめる！"
            }},
            {StoryBeatKind::halftime, "misugi", StoryPortraitExpression::neutral, {
                "Japan's Golden Generation has grown sharper than ever. Every duel matters.",
                "جيل اليابان الذهبي أصبح أكثر حدة من أي وقت مضى. كل التحام حاسم.",
                "全日本メンバーの連携が確実に進化している。後半も見応えがあるぞ。"
            }},
            {StoryBeatKind::rival_showdown, "hyuga", StoryPortraitExpression::shouting, {
                "Show me Brazil's best, Tsubasa! My Neo Tiger Shot won't lose to you!",
                "أرني أفضل ما تعلمته في البرازيل يا تسوباسا! تسديدتي لن تخسر أمامك!",
                "ブラジル仕込みの技を見せてみろ、翼！俺のタイガーは負けねえ！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "Now we are united as All-Japan Youth! Let us conquer the World Youth Cup together!",
                "الآن اتحدنا في منتخب شباب اليابان! لننطلق معاً نحو لقب كأس شباب العالم!",
                "これで全員が揃った！さあ、全日本ユースで世界一を掴みに行くぞ！"
            }}
        }}
    },
    {
        17u, CampaignStoryArc::world_youth,
        {"Stage 17: Asian Qualifier #1", "المرحلة \u206617\u2069: التصفيات الآسيوية \u20661\u2069", "第17戦・アジア予選初戦"},
        {"Syria Youth", "شباب سوريا", "シリアユース"},
        "syria_captain",
        {{
            {StoryBeatKind::pre_match, "coach_mikami", StoryPortraitExpression::neutral, {
                "Asian Qualifiers begin today. Respect every opponent and dictate play from minute 1.",
                "تبدأ التصفيات الآسيوية اليوم. احترموا كل خصم وافرضوا إيقاعكم منذ الدقيقة \u20661\u2069.",
                "今日からアジア予選が始まる。油断せず1分から自分たちのサッカーを貫け。"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::determined, {
                "Keep circulating the ball quickly to open lanes through their compact midfield.",
                "واصلوا تدوير الكرة بسرعة لفتح الممرات وسط تكتلهم الدفاعي.",
                "相手の中盤はコンパクトだ。速いパス回しでスペースを作っていこう。"
            }},
            {StoryBeatKind::rival_showdown, "syria_captain", StoryPortraitExpression::shouting, {
                "We will not hand Japan an easy opening victory!",
                "لن نمنح اليابان فوزاً سهلاً في المباراة الافتتاحية!",
                "日本に簡単な勝利は渡さない！全力で食い下がってみせる！"
            }},
            {StoryBeatKind::post_match, "hyuga", StoryPortraitExpression::smiling, {
                "Solid first win in Asia! Keep that scoring edge sharp.",
                "بداية قوية في آسيا! لنحافظ على هذه الحدة التهديفية.",
                "アジア予選の好スタートだ！この調子で点を奪い続けるぞ。"
            }}
        }}
    },
    {
        18u, CampaignStoryArc::world_youth,
        {"Stage 18: Asian Qualifier #2", "المرحلة \u206618\u2069: التصفيات الآسيوية \u20662\u2069", "第18戦・アジア予選第2戦"},
        {"China Youth", "شباب الصين", "中国ユース"},
        "ri_haisen",
        {{
            {StoryBeatKind::pre_match, "matsuyama", StoryPortraitExpression::determined, {
                "China Youth plays disciplined counter-football. Stay compact when we lose possession.",
                "يلعب منتخب شباب الصين بهجمات مرتدة منظمة. حافظوا على التماسك عند فقدان الكرة.",
                "中国ユースは統制の取れた速攻が持ち味だ。攻守の切り替えを徹底しよう。"
            }},
            {StoryBeatKind::halftime, "misaki", StoryPortraitExpression::neutral, {
                "Quick triangle passes between Tsubasa, Hyuga, and me will crack their line.",
                "التمريرات المثلثة السريعة بيني وبين تسوباسا وهيوغا ستفكك خطهم الخلفي.",
                "翼くんと日向くん、俺のトライアングルパスで守備網を崩せるはずだ。"
            }},
            {StoryBeatKind::rival_showdown, "ri_haisen", StoryPortraitExpression::determined, {
                "Japan's Golden Trio—let us see how you handle our coordinated press!",
                "الثلاثي الذهبي لليابان — لنرَ كيف تتعاملون مع ضغطنا المنظم!",
                "日本のゴールデントリオ、俺たちの連携プレスを突破できるか！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "Great team rhythm! Two wins from two in the Asian Qualifiers.",
                "إيقاع جماعي ممتاز! انتصاران متتاليان في التصفيات الآسيوية.",
                "いいリズムで勝てたな！アジア予選2連勝だ！"
            }}
        }}
    },
    {
        19u, CampaignStoryArc::world_youth,
        {"Stage 19: Asian Qualifier #3", "المرحلة \u206619\u2069: التصفيات الآسيوية \u20663\u2069", "第19戦・アジア予選第3戦"},
        {"Iran Youth", "شباب إيران", "イランユース"},
        "iran_ace",
        {{
            {StoryBeatKind::pre_match, "hyuga", StoryPortraitExpression::determined, {
                "Iran brings sheer physical strength and aerial dominance. We won't back down!",
                "يمتاز منتخب إيران بالقوة البدنية والكرات الهوائية. لن نتراجع خطوة!",
                "イランはフィジカルと高さが強みだ。当たり負けする気はねえぞ！"
            }},
            {StoryBeatKind::halftime, "jito", StoryPortraitExpression::shouting, {
                "Leave the aerial clearances to me! Push forward on every second ball!",
                "اتركوا الكرات الهوائية لي! اندفعوا للأمام على كل كرة مرتدة!",
                "空中戦の競り合いは俺に任せろ！セカンドボールを拾って攻めるぞ！"
            }},
            {StoryBeatKind::rival_showdown, "iran_ace", StoryPortraitExpression::shouting, {
                "Our power headers will overwhelm your defense in the box!",
                "ضرباتنا الرأسية القوية ستهز شباككم داخل المنطقة!",
                "このパワーと高さで日本の守りを押し潰す！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::exhausted, {
                "A rugged physical battle from kickoff to whistle, but Japan stood firm!",
                "معركة بدنية شاقة من البداية حتى الصافرة، لكن اليابان صمدت بقوة!",
                "最後まで激しい当たりだった……でも、よく競り勝った！"
            }}
        }}
    },
    {
        20u, CampaignStoryArc::world_youth,
        {"Stage 20: Asian Qualifier #4", "المرحلة \u206620\u2069: التصفيات الآسيوية \u20664\u2069", "第20戦・アジア予選第4戦"},
        {"North Korea Youth", "شباب كوريا الشمالية", "北朝鮮ユース"},
        "north_korea_ace",
        {{
            {StoryBeatKind::pre_match, "misugi", StoryPortraitExpression::neutral, {
                "North Korea presses tirelessly for all 90 minutes. Keep passes crisp and early.",
                "يضغط الخصم بلا كلل طوال \u206690\u2069 دقيقة. حافظوا على سرعة التمرير المبكر.",
                "北朝鮮は90分間休まずプレスをかけてくる。判断を速くしよう。"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::determined, {
                "Release the ball one beat faster so their double-teams arrive too late.",
                "مرروا الكرة أسرع بنبضة واحدة كي تتأخر رقابة الخصم المزدوجة.",
                "ワンテンポ速く球を離せば、相手の二人目の寄せが間に合わないはずだ。"
            }},
            {StoryBeatKind::rival_showdown, "north_korea_ace", StoryPortraitExpression::determined, {
                "We will not concede an inch of the midfield!",
                "لن نتنازل عن شبر واحد في وسط الملعب!",
                "中盤の主導権は一歩も譲らない！"
            }},
            {StoryBeatKind::post_match, "misaki", StoryPortraitExpression::smiling, {
                "Clean passing unlocked the entire pitch. Onto the Gulf showdown!",
                "التمرير المتقن فتح المساحات في كامل الملعب. نحو المواجهة القادمة!",
                "正確なパスワークが効いたな。次はいよいよ終盤戦だ！"
            }}
        }}
    },
    {
        21u, CampaignStoryArc::world_youth,
        {"Stage 21: Asian Qualifier #5", "المرحلة \u206621\u2069: التصفيات الآسيوية \u20665\u2069", "第21戦・アジア予選第5戦"},
        {"Saudi Arabia Youth", "شباب السعودية", "サウジアラビアユース"},
        "saudi_ace",
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "Saudi Arabia's skillful forwards can break open any gap with sudden pace!",
                "مهاجمو السعودية المهاريون قادرون على استغلال أي ثغرة بسرعة خاطفة!",
                "サウジアラビアの鋭い個人技とスピードには要注意だ！"
            }},
            {StoryBeatKind::halftime, "wakashimazu", StoryPortraitExpression::shocked, {
                "Their wing bursts catch defenders off-balance—stay tight on the far post!",
                "انطلاقاتهم على الأطراف تربك الدفاع — راقبوا القائم البعيد بإحكام!",
                "サイドからの切り込みが速い！ファーサイドのケアを忘れるな！"
            }},
            {StoryBeatKind::rival_showdown, "saudi_ace", StoryPortraitExpression::shouting, {
                "Watch our wing speed slice right through Japan's backline!",
                "شاهدوا سرعة أجنحتنا وهي تخترق دفاع اليابان!",
                "俺たちのスピードとテクニックで日本の守備を切り裂く！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "One match left in Asia! South Korea awaits us for the top seed!",
                "بقيت مباراة واحدة في آسيا! كوريا الجنوبية تنتظرنا على الصدارة!",
                "アジア予選も残すところあと一戦！韓国戦に勝って世界へ行くぞ！"
            }}
        }}
    },
    {
        22u, CampaignStoryArc::world_youth,
        {"Stage 22: Asian Qualifier Final", "المرحلة \u206622\u2069: نهائي تصفيات آسيا", "第22戦・アジア予選決勝"},
        {"South Korea Youth", "شباب كوريا الجنوبية", "韓国ユース"},
        "sha_shungun",
        {{
            {StoryBeatKind::pre_match, "hyuga", StoryPortraitExpression::determined, {
                "South Korea's twin aces stand between us and the World Youth Cup! Full throttle!",
                "ثنائي كوريا الجنوبية يقف بيننا وبين كأس العالم للشباب! بكل قوتنا!",
                "韓国のツートップを倒して世界大会へ行く！最初から全開だ！"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::exhausted, {
                "They match every attack with fierce determination. Let us give it all in the second half!",
                "يردون على كل هجمة بعزيمة شرسة. لنبذل كل ما لدينا في الشوط الثاني!",
                "凄まじい執念だ……後半は俺たちの想いを全てボールに込めよう！"
            }},
            {StoryBeatKind::rival_showdown, "sha_shungun", StoryPortraitExpression::shouting, {
                "Asia's ticket belongs to South Korea! Take our Twin Striker Volley!",
                "بطاقة آسيا من حق كوريا الجنوبية! تصدوا لتسديدتنا الصاروخية!",
                "アジア代表の座は渡さない！俺たちのコンビネーションを止められるか！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "We qualified as Asian Champions! Next stop—the World Youth Cup in Brazil!",
                "تأهلنا أبطالاً لآسيا! المحطة التالية: كأس العالم للشباب في البرازيل!",
                "やった、アジア予選突破だ！いざ、ブラジルのワールドユース本大会へ！"
            }}
        }}
    },
    {
        23u, CampaignStoryArc::world_youth,
        {"Stage 23: Brazil Camp Warm-Up", "المرحلة \u206623\u2069: ودية معسكر البرازيل", "第23戦・ブラジル合宿テストマッチ"},
        {"Vasco da Gama", "فاسكو دا غاما", "バスコ・ダ・ガマ"},
        "amaro",
        {{
            {StoryBeatKind::pre_match, "roberto", StoryPortraitExpression::smiling, {
                "Welcome back to Brazil, Japan! Test your new combinations against Vasco da Gama!",
                "أهلاً بكم في البرازيل يا منتخب اليابان! اختبروا خططكم الجديدة أمام فاسكو دا غاما!",
                "ようこそブラジルへ！バスコ・ダ・ガマを相手に今の実力を試せ！"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::determined, {
                "The Brazilian tempo is faster than Asia's. Keep tuning our timing before the group stage.",
                "الإيقاع البرازيلي أسرع من آسيا. لنضبط توقيتنا قبل دور المجموعات.",
                "ブラジルのリズムはアジアより速い。本大会前にしっかりタイミングを合わせよう。"
            }},
            {StoryBeatKind::rival_showdown, "amaro", StoryPortraitExpression::determined, {
                "Show us if Japan's #10 is ready for the world's finest clubs!",
                "أرونا إن كان رقم \u206610\u2069 في اليابان مستعداً لأقوى أندية العالم!",
                "日本の10番が世界の舞台で通用するか、ここで試してやる！"
            }},
            {StoryBeatKind::post_match, "roberto", StoryPortraitExpression::neutral, {
                "A promising warm-up—but the true World Youth monsters begin next match.",
                "مباراة تحضيرية مبشرة — لكن عمالقة شباب العالم يبدأون من المباراة القادمة.",
                "いいテストマッチだったな。だが本当の世界の壁はここからだぞ。"
            }}
        }}
    },
    {
        24u, CampaignStoryArc::world_youth,
        {"Stage 24: World Youth Opener", "المرحلة \u206624\u2069: افتتاح بطولة العالم للشباب", "第24戦・ワールドユース開幕"},
        {"Poland Youth", "شباب بولندا", "ポーランドユース"},
        "maher",
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "World Youth Cup Matchday 1! Let us show the world Japanese football!",
                "الجولة \u20661\u2069 من كأس العالم للشباب! لنُرِ العالم كرة القدم اليابانية!",
                "ワールドユース本大会第1戦！日本のサッカーを世界に見せつけよう！"
            }},
            {StoryBeatKind::halftime, "misaki", StoryPortraitExpression::neutral, {
                "Poland's Maher fires on sight—keep defenders between him and the box.",
                "ماهر يسدد فور سنوح الفرصة — أبقوا مدافعين أمامه دائماً.",
                "ポーランドのマーヘルは少しでも空くと撃ってくる。寄せを遅らせるな。"
            }},
            {StoryBeatKind::rival_showdown, "maher", StoryPortraitExpression::shouting, {
                "Japan won't survive Poland's lightning counterattacks!",
                "لن تصمد اليابان أمام هجمات بولندا المرتدة الصاعقة!",
                "ポーランドの電光石火のカウンターを受けてみろ！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "First World Youth victory secured! Now onward through the group stage!",
                "تحقق أول انتصار في بطولة العالم! لنواصل التقدم في دور المجموعات!",
                "本大会初戦突破！この勢いでグループリーグを駆け抜けよう！"
            }}
        }}
    },
    {
        25u, CampaignStoryArc::world_youth,
        {"Stage 25: Fortress England", "المرحلة \u206625\u2069: حصن إنجلترا الدفاعي", "第25戦・英国の鉄壁"},
        {"England Youth", "شباب إنجلترا", "イングランドユース"},
        "robson",
        {{
            {StoryBeatKind::pre_match, "hyuga", StoryPortraitExpression::shouting, {
                "Robson thinks no forward can break England's defense—I'll smash right through!",
                "يظن روبسون أن أحداً لا يخترق دفاع إنجلترا — سأحطمه بتسديدتي!",
                "ロブソンの壁だろうが関係ねえ！俺のシュートでぶち破ってやる！"
            }},
            {StoryBeatKind::halftime, "ishizaki", StoryPortraitExpression::exhausted, {
                "Man, English tackles are tough! Good thing we kept our shape in the first half.",
                "التحامات الإنجليز قوية جداً! جيد أننا حافظنا على توازننا في الشوط الأول.",
                "イングランドの当たり、マジで強烈だな……前半をよく耐えたぜ。"
            }},
            {StoryBeatKind::rival_showdown, "robson", StoryPortraitExpression::determined, {
                "I am Robson, captain of England! Not a single striker gets past me!",
                "أنا روبسون قائد إنجلترا! لن يمر أي مهاجم من أمامي!",
                "イングランド主将ロブソンの前を簡単に通れると思うなよ！"
            }},
            {StoryBeatKind::post_match, "hyuga", StoryPortraitExpression::smiling, {
                "Even England's wall couldn't stop Japan's attack!",
                "حتى جدار إنجلترا لم يصمد أمام هجوم اليابان!",
                "イングランドの壁も打ち破ったぞ！次もぶっ飛ばしてやる！"
            }}
        }}
    },
    {
        26u, CampaignStoryArc::world_youth,
        {"Stage 26: Giant Keeper Rashin", "المرحلة \u206626\u2069: الحارس العملاق راشين", "第26戦・鋼鉄の守護神"},
        {"USSR Youth", "شباب الاتحاد السوفيتي", "ソ連ユース"},
        "rashin",
        {{
            {StoryBeatKind::pre_match, "misugi", StoryPortraitExpression::determined, {
                "Rashin's wingspan covers nearly the entire goal. Combine passes to create close-range shots.",
                "ذراعا راشين تغطيان المرمى بالكامل تقريباً. اصنعوا فرصاً قريبة بالتمريرات.",
                "ラシーンの守備範囲は広い。コンビネーションでゴール前まで崩そう。"
            }},
            {StoryBeatKind::halftime, "hyuga", StoryPortraitExpression::shocked, {
                "He caught my Tiger Shot cleanly?! We need Twin Shots or Cyclone power to beat him!",
                "أمسك تسديدة النمر بيديه\u061F! نحتاج إلى التسديدة المزدوجة أو الإعصار لهزيمته!",
                "タイガーショットを止められただと！？ツインかサイクロンで打ち破るしかない！"
            }},
            {StoryBeatKind::rival_showdown, "rashin", StoryPortraitExpression::shouting, {
                "No ordinary strike can pierce the iron wall of Rashin!",
                "لا تسديدة عادية تخترق الجدار الحديدي للحارس راشين!",
                "並のシュートでこのラシーンのゴールを割ることはできない！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "Combined teamwork cracked even Rashin's fortress!",
                "العمل الجماعي المتكامل اخترق حتى حصن راشين!",
                "みんなの力を合わせたシュートが、ついにラシーンを破った！"
            }}
        }}
    },
    {
        27u, CampaignStoryArc::world_youth,
        {"Stage 27: Artistic France", "المرحلة \u206627\u2069: أناقة فرنسا الفنية", "第27戦・華麗なるフランス"},
        {"France Youth", "شباب فرنسا", "フランスユース"},
        "pierre",
        {{
            {StoryBeatKind::pre_match, "misaki", StoryPortraitExpression::smiling, {
                "Pierre! Let us play the cleanest, most brilliant duel of the World Youth Cup!",
                "بيير! لنقدم أجمل وأرقى مواجهة كروية في بطولة العالم للشباب!",
                "ピエール！ワールドユースで最高の勝負をしよう！"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::determined, {
                "Pierre's Slider Shot and Napoleon's power test both our keeper and midfield.",
                "تسديدة بيير المنحنية وقوة نابليون تختبران حارسنا وخط وسطنا معاً.",
                "ピエールのスライダーシュートとナポレオンの砲撃、どちらも一瞬も油断できない。"
            }},
            {StoryBeatKind::rival_showdown, "pierre", StoryPortraitExpression::determined, {
                "En garde, Misaki! Witness the beauty of my Slider Shot!",
                "استعد يا ميساكي! شاهد جمال تسديدتي المنحنية!",
                "いくよ、岬！僕のスライダーシュートの輝きを見せる時だ！"
            }},
            {StoryBeatKind::post_match, "pierre", StoryPortraitExpression::smiling, {
                "Magnifique, Japan! May our paths cross again at the top of the world.",
                "رائع يا منتخب اليابان! أتمنى أن نلتقي مجدداً على قمة العالم.",
                "見事だよ、日本！また世界の頂点で戦おう、岬！"
            }}
        }}
    },
    {
        28u, CampaignStoryArc::world_youth,
        {"Stage 28: Aztec Rhythm", "المرحلة \u206628\u2069: إيقاع الأزتيك المكسيكي", "第28戦・陽気なアステカ"},
        {"Mexico Youth", "شباب المكسيك", "メキシコユース"},
        "espadas",
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "Mexico's Espadas leaps like an acrobat and joins attacks from deep!",
                "حارس المكسيك إسباداس يقفز بمرونة مذهلة ويشارك في بناء الهجمات!",
                "メキシコのエスパダスは驚異的な跳躍力を持つ攻撃的GKだ！"
            }},
            {StoryBeatKind::halftime, "wakabayashi", StoryPortraitExpression::neutral, {
                "Stay disciplined against their sudden overlaps. Wait for a clear angle before shooting.",
                "حافظوا على الانضباط أمام انطلاقاتهم المفاجئة وانتظروا زاوية واضحة للتسديد.",
                "相手の変則的な動きに惑わされるな。確実なコースを狙って撃とう。"
            }},
            {StoryBeatKind::rival_showdown, "espadas", StoryPortraitExpression::shouting, {
                "Nobody scores past Mexico's Miracle Keeper!",
                "لن يسجل أحد في مرمى الحارس المعجزة للمكسيك!",
                "ミラクルキーパーのゴールは誰にも割らせないぜ！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "What an acrobatic battle! Japan marches on to face Europe's finest!",
                "يا لها من مباراة استعراضية مثيرة! اليابان تتقدم لمواجهة نخبة أوروبا!",
                "すごいアクロバットだった……さあ、次はヨーロッパの強豪だ！"
            }}
        }}
    },
    {
        29u, CampaignStoryArc::world_youth,
        {"Stage 29: Golden Right Arm", "المرحلة \u206629\u2069: الذراع اليمنى الذهبية", "第29戦・黄金の右腕"},
        {"Italy Youth", "شباب إيطاليا", "イタリアユース"},
        "hernandez",
        {{
            {StoryBeatKind::pre_match, "hyuga", StoryPortraitExpression::determined, {
                "Gino Hernandez calls his right arm invincible. Let us put that claim to the test!",
                "يصف جينو هيرنانديز ذراعه اليمنى بأنها لا تُقهر. لنختبر ذلك على أرض الملعب!",
                "ヘルナンデスの黄金の右腕だろうが、俺たちのシュートで打ち砕く！"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::exhausted, {
                "Italy's Catenaccio bends without breaking... We must overload their wings to create space.",
                "دفاع الكاتيناتشو الإيطالي صلب للغاية... علينا الضغط عبر الأجنحة لخلق المساحات.",
                "イタリアのカテナチオは堅い……サイドから揺さぶって綻びを作ろう。"
            }},
            {StoryBeatKind::rival_showdown, "hernandez", StoryPortraitExpression::determined, {
                "With my Golden Right Arm, Italy's goal remains spotless!",
                "بذراعي اليمنى الذهبية، سيبقى مرمى إيطاليا عصياً على الاختراق!",
                "この黄金の右腕がある限り、イタリアのゴールは完璧だ！"
            }},
            {StoryBeatKind::post_match, "hyuga", StoryPortraitExpression::smiling, {
                "We broke the Catenaccio! Every shot counted right up to the whistle!",
                "لقد كسرنا الكاتيناتشو! كل تسديدة صنعت الفارق حتى الصافرة!",
                "カテナチオをこじ開けたぞ！最高のゴールだったな！"
            }}
        }}
    },
    {
        30u, CampaignStoryArc::world_youth,
        {"Stage 30: Total Football", "المرحلة \u206630\u2069: الكرة الشاملة الهولندية", "第30戦・トータルフットボール"},
        {"Netherlands Youth", "شباب هولندا", "オランダユース"},
        "liberta",
        {{
            {StoryBeatKind::pre_match, "misugi", StoryPortraitExpression::shocked, {
                "Netherlands rotates every outfielder seamlessly! Track zones, not just single markers.",
                "هولندا تبدّل مراكز جميع اللاعبين بسلاسة! راقبوا المساحات لا الأسماء فقط.",
                "オランダは全員がポジションを入れ替えるトータルフットボールだ！注意しろ！"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::determined, {
                "Counter their Total Football with our own fluid triangle combinations!",
                "لنواجه كرتهم الشاملة بتمريراتنا المثلثة السريعة وتعاون الفريق كله!",
                "相手の流動的な動きには、俺たちの連動したパス回しで対抗しよう！"
            }},
            {StoryBeatKind::rival_showdown, "liberta", StoryPortraitExpression::shouting, {
                "Five Dutch attackers move as one! Can Japan keep up?",
                "خمسة مهاجمين هولنديين يتحركون كرجل واحد! هل تستطيع اليابان المجاراة؟",
                "俺たちのトータルフットボールの波に飲み込まれるなよ！"
            }},
            {StoryBeatKind::post_match, "misugi", StoryPortraitExpression::smiling, {
                "Tactical discipline carried us through! Now the knockout rounds await!",
                "الانضباط التكتيكي منحنا التفوق! الآن تبدأ الأدوار الإقصائية!",
                "戦術的な規律が勝利を掴んだ！さあ、いよいよ決勝トーナメントだ！"
            }}
        }}
    },
    {
        31u, CampaignStoryArc::world_youth,
        {"Stage 31: Knockout — Uruguay", "المرحلة \u206631\u2069: دور الـ\u206616\u2069 أمام أوروغواي", "第31戦・決勝T 対ウルグアイ"},
        {"Uruguay Youth", "شباب أوروغواي", "ウルグアイユース"},
        "victorino",
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "Knockout round begins! Victorino leads Uruguay's full national youth squad!",
                "بدأت مرحلة خروج المغلوب! فيكتورينو يقود منتخب أوروغواي للشباب بكل قوته!",
                "負ければ終わりのトーナメント！ビクトリーノ率いるウルグアイを迎え撃つ！"
            }},
            {StoryBeatKind::halftime, "matsuyama", StoryPortraitExpression::exhausted, {
                "Their pace down both wings is relentless. Hold the line and hit on the break!",
                "سرعتهم على الجناحين لا تهدأ. حافظوا على التماسك واضربوا في المرتدات!",
                "両サイドの突破力が凄まじい。粘り強く守ってチャンスを待とう。"
            }},
            {StoryBeatKind::rival_showdown, "victorino", StoryPortraitExpression::shouting, {
                "This time I'll race straight past Wakabayashi as well!",
                "هذه المرة سأتجاوز حتى واكاباياشي بسرعتي!",
                "今度こそ若林からもゴールを奪ってやるぞ！"
            }},
            {StoryBeatKind::post_match, "wakabayashi", StoryPortraitExpression::determined, {
                "Not on my watch, Victorino. On to the quarterfinals against Argentina!",
                "ليس في مرمى غينزو يا فيكتورينو. إلى ربع النهائي أمام الأرجنتين!",
                "そう簡単には抜かせんぞ、ビクトリーノ。次は準々決勝、アルゼンチンだ！"
            }}
        }}
    },
    {
        32u, CampaignStoryArc::world_youth,
        {"Stage 32: Quarterfinal — Genius Diaz", "المرحلة \u206632\u2069: ربع النهائي أمام العبقري دياز", "第32戦・準々決勝 対アルゼンチン"},
        {"Argentina Youth", "شباب الأرجنتين", "アルゼンチンユース"},
        "diaz",
        {{
            {StoryBeatKind::pre_match, "tsubasa", StoryPortraitExpression::determined, {
                "Quarterfinal! Juan Diaz and Alan Pascal bring dazzling Argentine flair.",
                "ربع النهائي! خوان دياز وآلان باسكال يجلبان سحر الكرة الأرجنتينية.",
                "準々決勝はアルゼンチン！天才ディアスとパスカルのコンビに挑む！"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::shocked, {
                "Diaz dribbled through four defenders alone! We must double-team his pivot!",
                "راوغ دياز أربعة مدافعين وحده! يجب أن نحاصره بلاعبين عند استلامه الكرة!",
                "ディアスの個人技が凄すぎる……二人で挟み込んで自由にさせないぞ！"
            }},
            {StoryBeatKind::rival_showdown, "diaz", StoryPortraitExpression::smiling, {
                "Let us dance, Japanese #10! Show me who truly rules the #10 shirt!",
                "لنتبارز أيها الرقم \u206610\u2069 الياباني! لنرَ من يستحق قميص الرقم \u206610\u2069!",
                "さあ踊ろうぜ、日本の10番！どちらが本物の10番か勝負だ！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::exhausted, {
                "What an exhausting duel with Diaz... Semifinals, here comes Japan!",
                "يا له من صراع منهك أمام دياز... نصف النهائي، ها نحن قادمون!",
                "ディアスとの勝負は本当に痺れた……ついに準決勝進出だ！"
            }}
        }}
    },
    {
        33u, CampaignStoryArc::world_youth,
        {"Stage 33: Semifinal — Young Emperor", "المرحلة \u206633\u2069: نصف النهائي أمام الإمبراطور", "第33戦・準決勝 対西ドイツ"},
        {"West Germany Youth", "شباب ألمانيا الغربية", "西ドイツユース"},
        "schneider",
        {{
            {StoryBeatKind::pre_match, "wakabayashi", StoryPortraitExpression::determined, {
                "Semifinal against West Germany! Schneider and Phantom Keeper Müller stand before us!",
                "نصف النهائي أمام ألمانيا الغربية! شنايدر والحارس العملاق مولر أمامنا!",
                "準決勝は西ドイツ！シュナイダーと幻のキーパー・ミューラーが相手だ！"
            }},
            {StoryBeatKind::halftime, "hyuga", StoryPortraitExpression::shocked, {
                "Müller stopped my Neo Tiger Shot with one hand?! We can't give up now!",
                "صد مولر تسديدة النمر المطورة بيد واحدة\u061F! لن نستسلم الآن مهما حدث!",
                "ミューラーに片手で止められただと！？だがここで折れるわけにはいかねえ！"
            }},
            {StoryBeatKind::rival_showdown, "schneider", StoryPortraitExpression::shouting, {
                "Feel the heat of the Young Emperor—Fire Shot!!",
                "تذوقوا لهيب الإمبراطور الشاب — التسديدة النارية!!",
                "若き皇帝の力を見せてやる！ファイヤーショット！！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::exhausted, {
                "We defeated West Germany!! One last match—Brazil in the World Youth Final!",
                "لقد هزمنا ألمانيا الغربية!! بقيت مباراة أخيرة — البرازيل في نهائي العالم!",
                "西ドイツに勝ったぞ！！残るはあと一つ、ブラジルとの決勝戦だ！"
            }}
        }}
    },
    {
        34u, CampaignStoryArc::world_youth,
        {"Stage 34: World Youth Grand Final", "المرحلة \u206634\u2069: النهائي الكبير أمام البرازيل", "第34戦・ワールドユース決勝"},
        {"Brazil Youth", "شباب البرازيل", "ブラジルユース"},
        "coimbra",
        {{
            {StoryBeatKind::pre_match, "roberto", StoryPortraitExpression::determined, {
                "Show me everything you have built, Tsubasa! Here comes Brazil at full strength!",
                "أرني كل ما بنيته يا تسوباسا! ها هي البرازيل بكامل قوتها في النهائي الكبير!",
                "翼、お前が築き上げた全てを見せてくれ！これがブラジルの全力だ！"
            }},
            {StoryBeatKind::halftime, "tsubasa", StoryPortraitExpression::exhausted, {
                "Brazil's speed and technique are beyond anything we have faced... Yet we will never quit!",
                "سرعة البرازيل ومهارتها تفوق كل ما واجهناه... ومع ذلك لن نستسلم أبداً!",
                "ブラジルの強さは想像以上だ……でも、俺たちの夢はここで終わらない！"
            }},
            {StoryBeatKind::rival_showdown, "coimbra", StoryPortraitExpression::shouting, {
                "I am Coimbra! Watch the Mach Shot tear across the Maracanã!",
                "أنا كوامبرا! شاهدوا تسديدة ماخ تخترق سماء ماراكانا!",
                "俺はコインブラ！マッハシュートの閃光を見せてやる！"
            }},
            {StoryBeatKind::post_match, "tsubasa", StoryPortraitExpression::smiling, {
                "We are the World Youth Champions!! Thank you, Roberto—thank you, everyone!",
                "نحن أبطال العالم للشباب!! شكراً لك يا روبرتو — شكراً لكم جميعاً!",
                "やった……ワールドユース優勝だ！！ロベルト、みんな、ありがとう！！"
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

void validate_trilingual_field(const CampaignStoryText& field, std::string_view context) {
    std::vector<char32_t> scalars;

    if (!decode_utf8_scalars_checked(field.en, scalars) || !has_non_whitespace(scalars)) {
        throw std::invalid_argument(std::string(context) + ": invalid or empty EN text");
    }

    if (!decode_utf8_scalars_checked(field.ar, scalars) || !has_non_whitespace(scalars)) {
        throw std::invalid_argument(std::string(context) + ": invalid or empty AR text");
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

std::string make_beat_id(std::uint8_t stage, StoryBeatKind kind) {
    std::string id = "stage_";
    if (stage < 10u) {
        id.push_back('0');
    }
    id += std::to_string(static_cast<unsigned>(stage));
    id.push_back('_');
    id += to_string(kind);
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
        stage_story.beats.reserve(seed.beats.size());

        for (const auto& bseed : seed.beats) {
            const SpeakerSeed* speaker = find_speaker_seed(bseed.speaker_id);
            if (!speaker) {
                throw std::invalid_argument("Unknown speaker_id in story catalog seed");
            }
            CampaignStoryBeat beat{};
            beat.beat_id = make_beat_id(seed.stage, bseed.kind);
            beat.kind = bseed.kind;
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

std::vector<CampaignStoryBeat> query_campaign_story_beats(
    std::uint8_t stage,
    std::optional<StoryBeatKind> kind) {
    const auto& st = get_campaign_stage_story(stage);
    std::vector<CampaignStoryBeat> out;
    for (const auto& beat : st.beats) {
        if (!kind.has_value() || beat.kind == *kind) {
            out.push_back(beat);
        }
    }
    return out;
}

const CampaignStoryBeat* find_campaign_story_beat(
    std::uint8_t stage,
    StoryBeatKind kind) noexcept {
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

    std::unordered_set<std::string> seen_beat_ids;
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
        validate_trilingual_field(st.arc_title, stage_ctx + ".arc_title");
        validate_trilingual_field(st.stage_title, stage_ctx + ".stage_title");
        validate_trilingual_field(st.opponent_name, stage_ctx + ".opponent_name");

        if (st.beats.empty()) {
            throw std::invalid_argument(stage_ctx + ": stage must have at least one beat");
        }

        std::array<bool, 4> seen_kinds{};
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

            const auto kind_idx = static_cast<unsigned>(beat.kind);
            if (kind_idx >= 4u) {
                throw std::invalid_argument(stage_ctx + ": invalid beat kind");
            }
            seen_kinds[kind_idx] = true;

            validate_trilingual_field(beat.speaker_name, beat.beat_id + ".speaker_name");
            validate_trilingual_field(beat.text, beat.beat_id + ".text");
        }

        for (std::size_t k = 0u; k < seen_kinds.size(); ++k) {
            if (!seen_kinds[k]) {
                throw std::invalid_argument(stage_ctx + ": missing required beat kind");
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
    out.reserve(65536u);
    out += "{\"schema_version\":1,\"catalog_id\":\"classic_campaign_story_34_stages\",\"total_stages\":34,\"stages\":[";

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
        out += ",\"beats\":[";

        for (std::size_t b = 0u; b < st.beats.size(); ++b) {
            if (b > 0u) {
                out.push_back(',');
            }
            const auto& beat = st.beats[b];
            out += "{\"beat_id\":";
            append_json_escaped(out, beat.beat_id);
            out += ",\"kind\":";
            append_json_escaped(out, to_string(beat.kind));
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
