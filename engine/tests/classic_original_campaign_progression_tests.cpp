#include "captain/classic_original_campaign_progression.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
using Words = std::array<std::uint16_t, 11>;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
template<class F> void rejects(F run) {
    bool rejected = false;
    try { run(); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Malformed consumed campaign input was accepted");
}
bool same(const ExperienceState& a, const ExperienceState& b) {
    return a.campaign == b.campaign && a.opponent_stage == b.opponent_stage && a.totals == b.totals;
}
void winning_award_uses_full_word_and_all_physical_slots() {
    ExperienceContent content{}; content.stage_bases[16] = 513;
    ExperienceState state{254, 16, {0,1,2,3,4,5,6,7,8,9,10}};
    const auto original = state;
    const auto out = award_classic_original_campaign_experience(state, ClassicOriginalCampaignResult::win, content);
    require(out.totals == Words{513,514,515,516,517,518,519,520,521,522,523},
        "Win truncated the stage high byte or omitted a physical word");
    require(out.campaign == 254 && out.opponent_stage == 16 && same(state, original),
        "Award changed metadata or its source state");
}
void loss_shifts_the_word_twice_before_adding() {
    ExperienceContent content{}; content.stage_bases[0] = 259;
    ExperienceState state{}; state.totals.fill(100);
    auto out = award_classic_original_campaign_experience(state, ClassicOriginalCampaignResult::loss, content);
    require(out.totals == Words{164,164,164,164,164,164,164,164,164,164,164},
        "Loss used byte truncation or rounded the full-word quarter award");
    content.stage_bases[0] = 65535;
    out = award_classic_original_campaign_experience(state, ClassicOriginalCampaignResult::loss, content);
    require(out.totals[0] == 16483 && out.totals[10] == 16483, "Loss quartered a signed value");
    content.stage_bases[0] = 3;
    require(same(award_classic_original_campaign_experience(state, ClassicOriginalCampaignResult::loss, content), state),
        "Sub-four loss reward was rounded upward");
}
void award_saturates_unsigned_words_at_both_boundaries() {
    ExperienceContent content{};
    ExperienceState state{2,33,{0,1,32767,32768,65000,65534,65535,100,200,300,400}};
    const auto original = state;
    require(same(award_classic_original_campaign_experience(state, ClassicOriginalCampaignResult::win, content), state),
        "Zero reward changed an XP or metadata byte");
    content.stage_bases[33] = 65535;
    require(award_classic_original_campaign_experience(state, ClassicOriginalCampaignResult::win, content).totals ==
        Words{65535,65535,65535,65535,65535,65535,65535,65535,65535,65535,65535},
        "Maximum reward wrapped instead of saturating");
    content.stage_bases[33] = 1;
    require(award_classic_original_campaign_experience(state, ClassicOriginalCampaignResult::win, content).totals ==
        Words{1,2,32768,32769,65001,65535,65535,101,201,301,401},
        "Award used signed saturation or lost the exact65535 boundary");
    require(same(state, original), "Saturation mutated the source state");
}
void invalid_award_stage_or_result_rejects_atomically() {
    const ExperienceContent content{};
    for (const auto stage : {std::uint8_t{34}, std::uint8_t{255}}) {
        ExperienceState state{199,stage,{}}; const auto original = state;
        rejects([&] { (void)award_classic_original_campaign_experience(state, ClassicOriginalCampaignResult::win, content); });
        require(same(state, original), "Invalid stage mutated the source state");
    }
    ExperienceState state{};
    for (const auto result : {2,255})
        rejects([&] { (void)award_classic_original_campaign_experience(state,
            static_cast<ClassicOriginalCampaignResult>(result), content); });
}
ClassicOriginalCampaignRemapContent remaps() {
    return {{{{1,2,3,4,5,6,7,8,9,0}, {9,8,7,6,5,4,3,2,1,0}, {2,2,0,9,9,1,3,4,5,6}}}};
}
void remap_uses_saved_image_and_preserves_word10() {
    const Words source{101,202,303,404,505,606,707,808,909,1010,65535};
    const auto original = source; const auto content = remaps();
    require(remap_classic_original_campaign_experience(source,6,content) ==
        Words{202,303,404,505,606,707,808,909,1010,101,65535}, "Stage6 remap read its own destination writes");
    require(remap_classic_original_campaign_experience(source,12,content) ==
        Words{1010,909,808,707,606,505,404,303,202,101,65535}, "Stage12 selected the wrong source row");
    require(remap_classic_original_campaign_experience(source,16,content) ==
        Words{303,303,101,1010,1010,202,404,505,606,707,65535},
        "Stage16 rejected duplicate sources or changed physical word10");
    require(source == original, "Remap mutated its source image");
}
void other_stages_do_not_consume_any_remap_row() {
    const Words source{0,1,2,3,4,5,6,7,8,9,10};
    ClassicOriginalCampaignRemapContent content{};
    for (auto& row : content.source_slots) row.fill(255);
    for (unsigned stage = 0; stage != 256; ++stage) {
        if (stage == 6 || stage == 12 || stage == 16) continue;
        require(remap_classic_original_campaign_experience(source,static_cast<std::uint8_t>(stage),content) == source,
            "An inactive remap row was consumed or a no-op stage changed XP");
    }
}
void only_consumed_remap_indices_must_be_in_range() {
    const Words source{0,1,2,3,4,5,6,7,8,9,10}; const auto original = source;
    for (const auto bad : {std::uint8_t{10},std::uint8_t{255}}) {
        auto content = remaps(); content.source_slots[0][9] = bad;
        rejects([&] { (void)remap_classic_original_campaign_experience(source,6,content); });
        require(source == original, "Malformed remap modified its input");
        require(remap_classic_original_campaign_experience(source,12,content) ==
            Words{9,8,7,6,5,4,3,2,1,0,10}, "Unconsumed invalid row blocked an independent valid row");
    }
}

unsigned number(std::istream& in, unsigned maximum) {
    unsigned value = 0;
    if (!(in >> value) || value > maximum) throw std::runtime_error("Invalid private observation number");
    return value;
}
void token(std::istream& in, const char* expected) {
    std::string actual;
    if (!(in >> actual) || actual != expected) throw std::runtime_error("Invalid private observation structure");
}
Words words(std::istream& in) {
    Words out{};
    for (auto& value : out) value = static_cast<std::uint16_t>(number(in,65535));
    return out;
}
void private_observations(const char* path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Cannot open private campaign observations");
    token(in,"CMJCAMPAIGNOBS1"); token(in,"BASES"); ExperienceContent content{};
    for (auto& value : content.stage_bases) value = static_cast<std::uint16_t>(number(in,65535));
    token(in,"REMAPS"); ClassicOriginalCampaignRemapContent mapping{};
    for (auto& row : mapping.source_slots)
        for (auto& value : row) value = static_cast<std::uint8_t>(number(in,9));
    token(in,"AWARDS"); const auto award_count = number(in,100000);
    require(award_count != 0, "Private campaign award scope is empty");
    for (unsigned i = 0; i < award_count; ++i) {
        token(in,"A"); ExperienceState state{};
        state.campaign = static_cast<std::uint8_t>(number(in,255));
        state.opponent_stage = static_cast<std::uint8_t>(number(in,33));
        const auto loss = number(in,1); state.totals = words(in); const auto expected = words(in);
        const auto out = award_classic_original_campaign_experience(state,
            loss ? ClassicOriginalCampaignResult::loss : ClassicOriginalCampaignResult::win,content);
        require(out.totals == expected && out.campaign == state.campaign && out.opponent_stage == state.opponent_stage,
            "Original campaign award observation differs");
    }
    token(in,"REMAPPINGS"); const auto remap_count = number(in,100000);
    require(remap_count != 0, "Private campaign remap scope is empty");
    for (unsigned i = 0; i < remap_count; ++i) {
        token(in,"R"); const auto stage = static_cast<std::uint8_t>(number(in,255));
        const auto source = words(in); const auto expected = words(in);
        require(remap_classic_original_campaign_experience(source,stage,mapping) == expected,
            "Original campaign remap observation differs");
    }
    token(in,"END"); std::string trailing;
    require(!(in >> trailing), "Trailing private campaign observations");
    std::cout << "PASS private awards=" << award_count << " remaps=" << remap_count << '\n';
}
}
int main(int argc, char** argv) {
    const std::pair<const char*,void(*)()> tests[] = {
        {"full_word",winning_award_uses_full_word_and_all_physical_slots},
        {"loss",loss_shifts_the_word_twice_before_adding},
        {"saturation",award_saturates_unsigned_words_at_both_boundaries},
        {"invalid_award",invalid_award_stage_or_result_rejects_atomically},
        {"saved_remap",remap_uses_saved_image_and_preserves_word10},
        {"no_remap",other_stages_do_not_consume_any_remap_row},
        {"invalid_remap",only_consumed_remap_indices_must_be_in_range}};
    unsigned failed = 0;
    for (const auto& test : tests) {
        try { test.second(); std::cout << "PASS " << test.first << '\n'; }
        catch (const std::exception& e) { ++failed; std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; }
    }
    if (failed) return 1;
    try {
        if (argc == 3 && std::string(argv[1]) == "--private-observations") private_observations(argv[2]);
        else if (argc != 1) throw std::invalid_argument("Expected --private-observations FILE");
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
    return 0;
}
