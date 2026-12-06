#include "captain/classic_campaign_story_catalog.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_assertions = 0;
int g_failures = 0;

void fail_at(const char* expr, int line, const std::string& detail = {}) {
    ++g_failures;
    std::cerr << "FAIL [line " << line << "]: " << expr;
    if (!detail.empty()) {
        std::cerr << " (" << detail << ")";
    }
    std::cerr << '\n';
}

void check_impl(bool cond, const char* expr, int line) {
    ++g_assertions;
    if (!cond) {
        fail_at(expr, line);
    }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

#define CHECK_THROWS(expr)                                              \
    do {                                                                \
        ++g_assertions;                                                 \
        bool threw = false;                                             \
        try {                                                           \
            (void)(expr);                                               \
        } catch (const std::invalid_argument&) {                        \
            threw = true;                                               \
        } catch (const std::exception& ex) {                            \
            fail_at(#expr, __LINE__, std::string("wrong exception: ") + ex.what()); \
            threw = true;                                               \
        }                                                               \
        if (!threw) {                                                   \
            fail_at(#expr, __LINE__, "expected std::invalid_argument"); \
        }                                                               \
    } while (false)

void test_stage_bounds_and_arcs() {
    using namespace captain;

    static_assert(kMinCampaignStoryStage == 1u, "min stage must be 1");
    static_assert(kMaxCampaignStoryStage == 34u, "max stage must be 34");
    static_assert(kTotalCampaignStoryStages == 34u, "total stages must be 34");
    CHECK(kMinCampaignStoryStage == 1u);
    CHECK(kMaxCampaignStoryStage == 34u);
    CHECK(kTotalCampaignStoryStages == 34u);

    CHECK(!is_valid_campaign_stage(0u));
    CHECK(is_valid_campaign_stage(1u));
    CHECK(is_valid_campaign_stage(6u));
    CHECK(is_valid_campaign_stage(7u));
    CHECK(is_valid_campaign_stage(15u));
    CHECK(is_valid_campaign_stage(16u));
    CHECK(is_valid_campaign_stage(34u));
    CHECK(!is_valid_campaign_stage(35u));
    CHECK(!is_valid_campaign_stage(255u));

    for (std::uint8_t s = 1u; s <= 6u; ++s) {
        CHECK(campaign_arc_for_stage(s) == CampaignStoryArc::sao_paulo);
    }
    for (std::uint8_t s = 7u; s <= 15u; ++s) {
        CHECK(campaign_arc_for_stage(s) == CampaignStoryArc::japan_youth);
    }
    for (std::uint8_t s = 16u; s <= 34u; ++s) {
        CHECK(campaign_arc_for_stage(s) == CampaignStoryArc::world_youth);
    }

    CHECK_THROWS(campaign_arc_for_stage(0u));
    CHECK_THROWS(campaign_arc_for_stage(35u));
    CHECK_THROWS(campaign_arc_for_stage(200u));

    CHECK(query_campaign_stages_by_arc(CampaignStoryArc::sao_paulo).size() == 6u);
    CHECK(query_campaign_stages_by_arc(CampaignStoryArc::japan_youth).size() == 9u);
    CHECK(query_campaign_stages_by_arc(CampaignStoryArc::world_youth).size() == 19u);
}

void test_enum_roundtrips() {
    using namespace captain;

    CHECK(to_string(CampaignStoryArc::sao_paulo) == "sao_paulo");
    CHECK(to_string(CampaignStoryArc::japan_youth) == "japan_youth");
    CHECK(to_string(CampaignStoryArc::world_youth) == "world_youth");
    CHECK(parse_campaign_story_arc("sao_paulo") == CampaignStoryArc::sao_paulo);
    CHECK(parse_campaign_story_arc("japan_youth") == CampaignStoryArc::japan_youth);
    CHECK(parse_campaign_story_arc("world_youth") == CampaignStoryArc::world_youth);
    CHECK(!parse_campaign_story_arc("unknown").has_value());

    CHECK(to_string(StoryBeatKind::pre_match) == "pre_match");
    CHECK(to_string(StoryBeatKind::halftime) == "halftime");
    CHECK(to_string(StoryBeatKind::rival_showdown) == "rival_showdown");
    CHECK(to_string(StoryBeatKind::post_match) == "post_match");
    CHECK(parse_story_beat_kind("pre_match") == StoryBeatKind::pre_match);
    CHECK(parse_story_beat_kind("halftime") == StoryBeatKind::halftime);
    CHECK(parse_story_beat_kind("rival_showdown") == StoryBeatKind::rival_showdown);
    CHECK(parse_story_beat_kind("post_match") == StoryBeatKind::post_match);
    CHECK(!parse_story_beat_kind("epilogue").has_value());

    CHECK(to_string(StoryPortraitExpression::neutral) == "neutral");
    CHECK(to_string(StoryPortraitExpression::determined) == "determined");
    CHECK(to_string(StoryPortraitExpression::shocked) == "shocked");
    CHECK(to_string(StoryPortraitExpression::shouting) == "shouting");
    CHECK(to_string(StoryPortraitExpression::smiling) == "smiling");
    CHECK(to_string(StoryPortraitExpression::exhausted) == "exhausted");
    CHECK(parse_story_portrait_expression("neutral") == StoryPortraitExpression::neutral);
    CHECK(parse_story_portrait_expression("determined") == StoryPortraitExpression::determined);
    CHECK(parse_story_portrait_expression("shocked") == StoryPortraitExpression::shocked);
    CHECK(parse_story_portrait_expression("shouting") == StoryPortraitExpression::shouting);
    CHECK(parse_story_portrait_expression("smiling") == StoryPortraitExpression::smiling);
    CHECK(parse_story_portrait_expression("exhausted") == StoryPortraitExpression::exhausted);
    CHECK(!parse_story_portrait_expression("angry").has_value());
}

void test_catalog_coverage_and_queries() {
    using namespace captain;

    const auto& catalog = classic_campaign_story_catalog();
    CHECK(catalog.size() == 34u);

    std::set<std::string> seen_expressions;
    std::set<std::string> seen_beat_ids;

    for (std::uint8_t s = 1u; s <= 34u; ++s) {
        const auto& st = get_campaign_stage_story(s);
        const auto* ptr = find_campaign_stage_story(s);
        CHECK(ptr != nullptr);
        if (ptr != nullptr) {
            CHECK(ptr == &st);
        }
        CHECK(st.stage == s);
        CHECK(st.opponent_team_id == static_cast<std::uint8_t>(s + 2u));
        CHECK(st.arc == campaign_arc_for_stage(s));
        CHECK(!st.rival_ace_id.empty());

        const auto all_beats = query_campaign_story_beats(s);
        CHECK(all_beats.size() == 4u);

        for (StoryBeatKind kind : {
                 StoryBeatKind::pre_match,
                 StoryBeatKind::halftime,
                 StoryBeatKind::rival_showdown,
                 StoryBeatKind::post_match}) {
            const auto filtered = query_campaign_story_beats(s, kind);
            CHECK(filtered.size() == 1u);
            const auto* beat = find_campaign_story_beat(s, kind);
            CHECK(beat != nullptr);
            if (beat != nullptr) {
                CHECK(beat->kind == kind);
                CHECK(filtered[0].beat_id == beat->beat_id);
                CHECK(!beat->speaker_id.empty());
                CHECK(!beat->text.en.empty());
                CHECK(!beat->text.ar.empty());
                CHECK(!beat->text.ja.empty());
                CHECK(seen_beat_ids.insert(beat->beat_id).second);
                seen_expressions.insert(std::string(to_string(beat->portrait_expression)));
            }
        }
    }

    CHECK(seen_beat_ids.size() == 136u);
    CHECK(seen_expressions.size() == 6u);

    // Specific canonical stage spot-checks across all 3 acts.
    CHECK(get_campaign_stage_story(1u).opponent_name.en == "Fluminense");
    CHECK(get_campaign_stage_story(6u).opponent_name.en == "Flamengo");
    CHECK(get_campaign_stage_story(7u).opponent_name.en == "Kunimi Gakuin");
    CHECK(get_campaign_stage_story(12u).opponent_name.en == "Toho Academy");
    CHECK(get_campaign_stage_story(15u).opponent_name.en == "Hamburger SV");
    CHECK(get_campaign_stage_story(16u).opponent_name.en == "All-Japan Youth");
    CHECK(get_campaign_stage_story(33u).opponent_name.en == "West Germany Youth");
    CHECK(get_campaign_stage_story(34u).opponent_name.en == "Brazil Youth");

    // Language helpers & RTL checks.
    CHECK(!is_story_language_rtl(ClassicLanguage::english));
    CHECK(is_story_language_rtl(ClassicLanguage::arabic));
    CHECK(!is_story_language_rtl(ClassicLanguage::japanese));

    const auto* st1_rival = find_campaign_story_beat(1u, StoryBeatKind::rival_showdown);
    CHECK(st1_rival != nullptr);
    if (st1_rival != nullptr) {
        CHECK(localized_story_text(st1_rival->text, ClassicLanguage::english) == st1_rival->text.en);
        CHECK(localized_story_text(st1_rival->text, ClassicLanguage::arabic) == st1_rival->text.ar);
        CHECK(localized_story_text(st1_rival->text, ClassicLanguage::japanese) == st1_rival->text.ja);
        CHECK(st1_rival->text.ar.find("\u2066" "10" "\u2069") != std::string::npos);
    }

    // Speaker query checks.
    const auto tsubasa_beats = query_campaign_beats_by_speaker("tsubasa");
    CHECK(tsubasa_beats.size() >= 20u);
    CHECK(query_campaign_beats_by_speaker("").empty());
    CHECK(query_campaign_beats_by_speaker("nonexistent_player").empty());

    // Invalid stage rejection.
    CHECK_THROWS(get_campaign_stage_story(0u));
    CHECK_THROWS(get_campaign_stage_story(35u));
    CHECK_THROWS(query_campaign_story_beats(0u));
    CHECK_THROWS(query_campaign_story_beats(35u, StoryBeatKind::pre_match));
    CHECK(find_campaign_stage_story(0u) == nullptr);
    CHECK(find_campaign_stage_story(35u) == nullptr);
    CHECK(find_campaign_story_beat(0u, StoryBeatKind::pre_match) == nullptr);
    CHECK(find_campaign_story_beat(35u, StoryBeatKind::post_match) == nullptr);
}

void test_validation_rejects_corrupt_catalogs() {
    using namespace captain;

    const auto valid = classic_campaign_story_catalog();
    validate_campaign_story_catalog(valid);

    // 1. Truncated catalog
    {
        auto bad = valid;
        bad.pop_back();
        CHECK_THROWS(validate_campaign_story_catalog(bad));
        CHECK_THROWS(export_campaign_story_catalog_json(bad));
    }

    // 2. Wrong stage number / arc mismatch
    {
        auto bad = valid;
        bad[0].stage = 2u;
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[6].arc = CampaignStoryArc::sao_paulo;
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }

    // 3. Empty beat list / missing beat kind / duplicate beat_id
    {
        auto bad = valid;
        bad[3].beats.clear();
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[3].beats.pop_back();
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[1].beats[0].beat_id = bad[0].beats[0].beat_id;
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }

    // 4. Empty or invalid trilingual content
    {
        auto bad = valid;
        bad[0].beats[0].text.en.clear();
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.ar = "No Arabic script";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.ar = "المرحلة 1 بدون عزل";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.ar = "المرحلة \u20661 بدون إغلاق";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.ja = "English only in JA";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.en = "bad\xFFutf8";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
}

void test_json_export_determinism() {
    using namespace captain;

    const std::string json1 = export_campaign_story_catalog_json();
    const std::string json2 = export_campaign_story_catalog_json();

    CHECK(!json1.empty());
    CHECK(json1 == json2);
    CHECK(json1.rfind("{\"schema_version\":1,\"catalog_id\":\"classic_campaign_story_34_stages\",\"total_stages\":34,\"stages\":[", 0) == 0);
    CHECK(json1.size() > 10000u);
    CHECK(json1.substr(json1.size() - 2u) == "]}");

    for (unsigned s = 1u; s <= 34u; ++s) {
        const std::string marker = "\"stage\":" + std::to_string(s) + ",";
        CHECK(json1.find(marker) != std::string::npos);
    }
    for (const char* expr : {"neutral", "determined", "shocked", "shouting", "smiling", "exhausted"}) {
        const std::string marker = std::string("\"portrait_expression\":\"") + expr + "\"";
        CHECK(json1.find(marker) != std::string::npos);
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--export-json") {
        std::cout << captain::export_campaign_story_catalog_json() << '\n';
        return 0;
    }

    test_stage_bounds_and_arcs();
    test_enum_roundtrips();
    test_catalog_coverage_and_queries();
    test_validation_rejects_corrupt_catalogs();
    test_json_export_determinism();

    if (g_failures != 0) {
        std::cerr << "FAILED: " << g_failures << " / " << g_assertions << " assertions\n";
        return 1;
    }
    std::cout << "PASS: classic_campaign_story_catalog_tests (" << g_assertions << " assertions, 34 stages)\n";
    return 0;
}
