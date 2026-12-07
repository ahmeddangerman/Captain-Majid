#include "captain/classic_localization.hpp"
#include "captain/phase_session.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

using namespace captain;

namespace {
void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}
} // namespace

int main() {
    try {
        // 1. Language code parsing (case-insensitive, narrow & wide, invalid rejection)
        require(parse_classic_language("en") == ClassicLanguage::english, "en parse failed");
        require(parse_classic_language("ENGLISH") == ClassicLanguage::english, "ENGLISH parse failed");
        require(parse_classic_language("ar") == ClassicLanguage::arabic, "ar parse failed");
        require(parse_classic_language(L"Arabic") == ClassicLanguage::arabic, "Arabic wide parse failed");
        require(parse_classic_language("ja") == ClassicLanguage::japanese, "ja parse failed");
        require(parse_classic_language("JP") == ClassicLanguage::japanese, "JP parse failed");
        require(!parse_classic_language("fr").has_value(), "unexpected unsupported language");
        require(!parse_classic_language(L"\u0639\u0631\u0628\u064a").has_value(), "non-ASCII code must reject cleanly");

        // 2. RTL metadata & chrome strings
        const auto en_chrome = classic_chrome_text(ClassicLanguage::english);
        const auto ar_chrome = classic_chrome_text(ClassicLanguage::arabic);
        const auto ja_chrome = classic_chrome_text(ClassicLanguage::japanese);
        require(!en_chrome.right_to_left && ar_chrome.right_to_left && !ja_chrome.right_to_left, "RTL flag mismatch");
        require(ar_chrome.game_title == L"الكابتن ماجد", "Arabic game title mismatch");
        require(ja_chrome.game_title == L"キャプテン翼II", "Japanese game title mismatch");

        // 3. Authentic NES action labels across all 5 Classic menu contexts
        require(classic_action_label(ClassicActionMenuKind::attack, 0, ClassicLanguage::arabic) == L"تسديدة", "AR shot label");
        require(classic_action_label(ClassicActionMenuKind::attack, 3, ClassicLanguage::japanese) == L"ワンツー", "JA one-two label");
        require(classic_action_label(ClassicActionMenuKind::keeper_save, 0, ClassicLanguage::english) == L"Catch", "EN keeper catch");
        require(classic_action_label(ClassicActionMenuKind::keeper_save, 1, ClassicLanguage::arabic) == L"إبعاد بالقبضة", "AR keeper punch");
        require(classic_action_label(ClassicActionMenuKind::field_defense, 0, ClassicLanguage::english) == L"Tackle", "EN field tackle");
        require(classic_action_label(ClassicActionMenuKind::field_defense, 6, ClassicLanguage::arabic) == L"عدم التدخل", "AR skip");
        require(classic_action_label(ClassicActionMenuKind::area_field_defense, 3, ClassicLanguage::english) == L"Block", "EN area block");
        require(classic_action_label(ClassicActionMenuKind::area_keeper_defense, 3, ClassicLanguage::arabic) == L"خروج الحارس", "AR keeper charge");
        require(classic_action_label(ClassicActionMenuKind::area_keeper_defense, 4, ClassicLanguage::japanese) == L"キーパー待機", "JA keeper stay");
        require(classic_action_label(ClassicActionMenuKind::attack, 255, ClassicLanguage::english) == L"Unavailable", "255 unavailable");
        require(classic_action_label(ClassicActionMenuKind::attack, 99, ClassicLanguage::english) == L"Action 99", "fallback action");

        // 4. Score RTL mirroring & bidi-safe numeric formatting
        require(classic_score_text(std::uint8_t{2}, std::uint8_t{1}, ClassicLanguage::english) == L"2  :  1", "LTR score order");
        require(classic_score_text(std::uint8_t{2}, std::uint8_t{1}, ClassicLanguage::arabic) == L"\u200e1\u200e  :  \u200e2\u200e", "RTL mirrored score order");
        require(classic_score_text(std::nullopt, std::uint8_t{0}, ClassicLanguage::arabic) == L"?  :  ?", "unknown score");

        // 5. Slot & HUD formatting
        require(classic_player_slot_text(0, ClassicLanguage::english) == L"Goalkeeper", "home keeper slot");
        require(classic_player_slot_text(11, ClassicLanguage::arabic) == L"حارس المرمى", "away keeper slot AR");
        require(classic_player_slot_text(10, ClassicLanguage::english) == L"Player 10", "field player slot");
        require(classic_defender_order_text(2, 4, ClassicLanguage::english) == L"Defender 2 of 4", "defender order EN");
        require(classic_clock_text(113, ClassicLanguage::english) == L"Clock  113", "clock EN");
        require(classic_replay_step_text(1294, 1890, ClassicLanguage::english) == L"Step 1294 / 1890", "replay step EN");

        // 6. General RTL layout mirroring, menu cursor, roster formatting & swappable name bank
        const auto ar_layout = classic_rtl_layout(ClassicLanguage::arabic);
        const auto en_layout = classic_rtl_layout(ClassicLanguage::english);
        require(ar_layout.right_to_left && ar_layout.menu_cursor_side == ClassicUiSide::right &&
                ar_layout.advance_indicator_side == ClassicUiSide::left &&
                ar_layout.jersey_number_side == ClassicUiSide::right, "Arabic RTL layout policy");
        require(!en_layout.right_to_left && en_layout.menu_cursor_side == ClassicUiSide::left &&
                en_layout.advance_indicator_side == ClassicUiSide::right &&
                en_layout.jersey_number_side == ClassicUiSide::left, "English LTR layout policy");
        require(classic_menu_item_text(L"تسديدة", true, ClassicLanguage::arabic) == L"\u25c4  تسديدة", "AR right cursor");
        require(classic_menu_item_text(L"Shot", true, ClassicLanguage::english) == L">  Shot", "EN left cursor");
        require(classic_roster_entry_text(10, L"تسوباسا", ClassicLanguage::arabic) == L"\u200e10\u200e  تسوباسا", "AR roster entry");
        require(classic_roster_entry_text(10, L"Tsubasa", ClassicLanguage::english) == L"#10 Tsubasa", "EN roster entry");
        require(classic_dialogue_prompt_text(L"تقدم", true, ClassicLanguage::arabic) == L"تقدم  \u25cf", "AR advance indicator");
        require(classic_player_type_name(32, ClassicLanguage::arabic) == L"ميسوغي", "AR default uses Japanese name");
        const ClassicNameBankOverride dub_override{{std::uint8_t{32u}, L"مازن"}};
        require(classic_player_type_name(32, ClassicLanguage::arabic, &dub_override) == L"مازن", "AR swappable override");

        // 7. Banner coverage across all enum values
        for (unsigned i = 0; i <= static_cast<unsigned>(ClassicBannerKind::replay_ended); ++i) {
            const auto kind = static_cast<ClassicBannerKind>(i);
            require(!classic_banner_text(kind, ClassicLanguage::english).empty(), "empty EN banner");
            require(!classic_banner_text(kind, ClassicLanguage::arabic).empty(), "empty AR banner");
            require(!classic_banner_text(kind, ClassicLanguage::japanese).empty(), "empty JA banner");
        }

        // 8. Lifecycle penalty cursor uses directional classic_menu_item_text in Arabic RTL
        {
            PhaseSessionState ps{};
            ps.phase = FieldSessionPhase::penalty_shootout_pending;
            ps.original_penalty.emplace();
            ps.original_penalty->stage = ClassicOriginalPenaltyStage::order_menu;
            ps.original_penalty->count430 = std::uint8_t{0u};
            ps.original_penalty->cursor624 = std::uint8_t{0u};
            const auto ar_pick = classic_lifecycle_text(ps, ClassicLanguage::arabic);
            require(ar_pick && !ar_pick->rows.empty(), "lifecycle AR order_menu missing");
            require(ar_pick->rows[1].find(L"\u25c4") != std::wstring::npos &&
                    ar_pick->rows[1].find(L"> ") == std::wstring::npos,
                    "lifecycle AR order_menu did not mirror cursor");

            ps.original_penalty->stage = ClassicOriginalPenaltyStage::action_menu;
            ps.action.emplace();
            ps.action->cursor = 128u;
            const auto ar_act = classic_lifecycle_text(ps, ClassicLanguage::arabic);
            require(ar_act && ar_act->rows.size() >= 2u, "lifecycle AR action_menu missing");
            require(ar_act->rows[1].find(L"\u25c4") != std::wstring::npos &&
                    ar_act->rows[1].find(L"> ") == std::wstring::npos,
                    "lifecycle AR action_menu did not mirror cursor");
        }

        // 9. Sprint 15 Wave B: Double-digit scoreboard, halftime/fulltime & PK trilingual parity
        {
            require(classic_score_text(std::uint8_t{12}, std::uint8_t{3}, ClassicLanguage::english) == L"12  :  3", "EN double-digit score");
            require(classic_score_text(std::uint8_t{12}, std::uint8_t{3}, ClassicLanguage::arabic) == L"\u200e3\u200e  :  \u200e12\u200e", "AR RTL mirrored double-digit score");
            require(classic_score_text(std::uint8_t{12}, std::uint8_t{3}, ClassicLanguage::japanese) == L"12  :  3", "JA double-digit score");

            PhaseSessionState ps{};
            ps.lifecycle.emplace();
            ps.lifecycle->stage = ClassicMatchLifecycleStage::interval;
            ps.lifecycle->period27 = std::uint8_t{0u};
            ps.phase = FieldSessionPhase::period_end;
            for (const auto lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
                const auto ht = classic_lifecycle_text(ps, lang);
                require(ht && !ht->title.empty() && !ht->help.empty(), "halftime lifecycle localization missing");
            }
            ps.phase = FieldSessionPhase::match_result_pending;
            ps.campaign.emplace();
            ps.campaign->last_result.emplace();
            ps.campaign->last_result->goals = {12u, 3u};
            ps.campaign->last_result->awarded_base = std::uint16_t{250u};
            const auto ar_res = classic_lifecycle_text(ps, ClassicLanguage::arabic);
            require(ar_res && ar_res->help.find(L"\u200e3\u200e  :  \u200e12\u200e") != std::wstring::npos,
                    "AR match result score lacked RTL numeric mirroring");
            require(!ar_res->rows.empty() && ar_res->rows[0].find(L"\u200e250\u200e") != std::wstring::npos,
                    "AR XP reward lacked LTR numeric isolation");

            ps.campaign.reset();
            ps.lifecycle.reset();
            ps.phase = FieldSessionPhase::penalty_shootout_pending;
            ps.original_penalty.emplace();
            ps.original_penalty->stage = ClassicOriginalPenaltyStage::order_menu;
            ps.original_penalty->count430 = std::uint8_t{5u};
            ps.original_penalty->cursor624 = std::uint8_t{0u};
            ps.original_penalty->order_known_mask = 0x1Fu;
            ps.original_penalty->order431 = {10u, 9u, 8u, 7u, 6u, 0u, 0u, 0u, 0u, 0u};
            ps.original_penalty->goals610 = {4u, 3u};
            for (const auto lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
                const auto pk_ord = classic_lifecycle_text(ps, lang);
                require(pk_ord && pk_ord->rows.size() == 2u && !pk_ord->rows[0].empty(), "PK 5-kicker order text missing");
            }
        }

        // 10. Sprint 15 Wave C: Replay step, controlled player, defender order & restart labels across EN/AR-RTL/JA
        {
            const auto ar_step = classic_replay_step_text(1234u, 5678u, ClassicLanguage::arabic);
            require(ar_step.find(L"\u200e1234\u200e") != std::wstring::npos &&
                    ar_step.find(L"\u200e5678\u200e") != std::wstring::npos,
                    "AR replay step lacked LTR numeric isolation");
            const auto ja_step = classic_replay_step_text(1234u, 5678u, ClassicLanguage::japanese);
            require(ja_step.find(L"1234") != std::wstring::npos && ja_step.find(L"5678") != std::wstring::npos,
                    "JA replay step missing digits");

            for (const auto lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
                require(!classic_controlled_player_text(10u, true, lang).empty(), "controlled carrier empty");
                require(!classic_controlled_player_text(5u, false, lang).empty(), "controlled defender empty");
                require(!classic_defender_order_text(1u, 3u, lang).empty(), "defender order empty");
                require(!classic_restart_style_text(2u, lang).empty(), "restart style empty");
                for (unsigned d = 0u; d < 4u; ++d) {
                    require(!classic_direction_label(static_cast<ClassicDirectionSlot>(d), lang).empty(),
                            "direction slot label empty");
                }
            }
        }

        // 11. Sprint 16 Wave C: Japanese-transliterated Arabic defaults + dub override parity across all 63 slots
        {
            for (std::uint8_t id = 1u; id <= 63u; ++id) {
                const auto en_n = classic_player_type_name(id, ClassicLanguage::english);
                const auto ar_n = classic_player_type_name(id, ClassicLanguage::arabic);
                const auto ja_n = classic_player_type_name(id, ClassicLanguage::japanese);
                require(!en_n.empty() && !ar_n.empty() && !ja_n.empty(), "missing default actor name");
            }
            require(classic_player_type_name(32u, ClassicLanguage::arabic) == L"\u0645\u064A\u0633\u0648\u063A\u064A",
                    "AR default for actor 32 must preserve Japanese transliteration");
            const ClassicNameBankOverride dub_pair{
                {std::uint8_t{1u}, L"\u0645\u0627\u062C\u062F"},
                {std::uint8_t{32u}, L"\u0645\u0627\u0632\u0646"}};
            require(classic_player_type_name(1u, ClassicLanguage::arabic, &dub_pair) == L"\u0645\u0627\u062C\u062F",
                    "AR dub override failed for actor 1");
            require(classic_player_type_name(32u, ClassicLanguage::arabic, &dub_pair) == L"\u0645\u0627\u0632\u0646",
                    "AR dub override failed for actor 32");
            require(!classic_player_type_name(2u, ClassicLanguage::arabic, &dub_pair).empty(),
                    "Unoverridden actor 2 fallback empty");
        }

        std::cout << "PASS classic_localization_tests\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
