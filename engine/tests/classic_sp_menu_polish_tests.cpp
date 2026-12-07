#include "captain/classic_sp_menu_polish.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <limits>
#include <string>

using namespace captain;

namespace {

int checks = 0;

void check(bool condition, const char* expr, int line) {
    ++checks;
    if (!condition) {
        std::cerr << "classic_sp_menu_polish_tests failed at line " << line << ": " << expr << '\n';
        std::exit(1);
    }
}

#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)

void test_mod_and_expansion_browser() {
    ClassicSpModBrowserModel browser;
    CHECK(browser.size() >= 3u);
    CHECK(browser.find_pack("classic_mod_kit") != nullptr);
    CHECK(browser.find_pack("rebirth_showcase_kit") != nullptr);
    CHECK(browser.find_pack("asia-cup-story-pack") != nullptr);

    // Scan actual repository workspace examples (classic_mod_kit & rebirth_showcase_kit live on disk).
    browser.scan_workspace_packs(std::filesystem::current_path());
    const auto* starter = browser.find_pack("classic_mod_kit");
    const auto* showcase = browser.find_pack("rebirth_showcase_kit");
    const auto* asia_cup = browser.find_pack("asia-cup-story-pack");
    CHECK(starter != nullptr && starter->installed_on_disk);
    CHECK(showcase != nullptr && showcase->installed_on_disk);
    CHECK(asia_cup != nullptr && asia_cup->is_expansion);

    CHECK(browser.select_by_id("asia-cup-story-pack"));
    CHECK(browser.toggle_selected_enabled());
    CHECK(browser.enabled_count() == 1u);
    CHECK(browser.find_pack("asia-cup-story-pack")->enabled);

    for (const auto lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
        const auto view = browser.build_view(lang);
        CHECK(view.total_count == browser.size());
        CHECK(view.enabled_count == 1u);
        CHECK(view.right_to_left == (lang == ClassicLanguage::arabic));
        CHECK(!view.title.empty());
        CHECK(!view.controls_hint.empty());
        for (const auto& card : view.cards) {
            CHECK(!card.title.empty());
            CHECK(!card.description.empty());
            CHECK(!card.status_badge.empty());
            CHECK(is_valid_utf8(card.title));
            CHECK(is_valid_utf8(card.description));
            CHECK(is_valid_utf8(card.status_badge));
            CHECK(!card.layer_badges.empty());
            for (const auto& lb : card.layer_badges) {
                CHECK(!lb.empty());
                CHECK(is_valid_utf8(lb));
            }
        }
    }
    const auto en_view = browser.build_view(ClassicLanguage::english);
    const auto ar_view = browser.build_view(ClassicLanguage::arabic);
    const auto ja_view = browser.build_view(ClassicLanguage::japanese);
    CHECK(en_view.cards[0].layer_badges.size() == ar_view.cards[0].layer_badges.size());
    CHECK(en_view.cards[0].layer_badges[0] == "Story");
    CHECK(ar_view.cards[0].layer_badges.back() != en_view.cards[0].layer_badges.front());
    CHECK(ja_view.cards[0].layer_badges[0] != en_view.cards[0].layer_badges[0]);

    // Clamping selection safety.
    browser.clamp_selection();
    CHECK(browser.selected_item() != nullptr);
}

void test_quick_toggles_and_json_atomicity() {
    ClassicSpQuickToggles toggles{};
    CHECK(!toggles.paused && !toggles.stats_drawer_open && !toggles.auto_next_text);
    CHECK(toggles.auto_next_delay_frames == kDefaultSpAutoNextDelayFrames);

    toggle_sp_pause(toggles);
    toggle_sp_stats_drawer(toggles);
    toggle_sp_auto_next(toggles);
    step_sp_auto_next_delay(toggles, 500); // clamped to 240
    CHECK(toggles.paused && toggles.stats_drawer_open && toggles.auto_next_text);
    CHECK(toggles.auto_next_delay_frames == kMaxSpAutoNextDelayFrames);

    const auto ar_bar = build_classic_sp_quick_toggle_bar(toggles, ClassicLanguage::arabic);
    CHECK(ar_bar.right_to_left);
    CHECK(ar_bar.pills.size() == 4u);
    // RTL reverses pill visual order so first logical item ("P" Pause) sits on the right.
    CHECK(ar_bar.pills.back().key_hint == "P");
    CHECK(is_valid_utf8(ar_bar.summary_line));

    const std::string json = serialize_classic_sp_quick_toggles_json(toggles);
    ClassicSpQuickToggles parsed{};
    CHECK(parse_classic_sp_quick_toggles_json(json, parsed));
    CHECK(parsed.paused == toggles.paused);
    CHECK(parsed.stats_drawer_open == toggles.stats_drawer_open);
    CHECK(parsed.auto_next_text == toggles.auto_next_text);
    CHECK(parsed.auto_next_delay_frames == kMaxSpAutoNextDelayFrames);

    // Atomic rejection leaves `parsed` untouched.
    const auto before = parsed;
    CHECK(!parse_classic_sp_quick_toggles_json("{\"schema_version\":1,\"paused\":99}", parsed));
    CHECK(parsed.auto_next_delay_frames == before.auto_next_delay_frames);
    CHECK(parsed.paused == before.paused);

    // Reject truncated, oversized key, trailing garbage, and out-of-range delay atomically.
    CHECK(!parse_classic_sp_quick_toggles_json(json.substr(0u, json.size() / 2u), parsed));
    CHECK(!parse_classic_sp_quick_toggles_json(json + " trailing", parsed));
    CHECK(!parse_classic_sp_quick_toggles_json(
        "{\"schema_version\":1,\"paused\":false,\"stats_drawer_open\":false,"
        "\"auto_next_text\":false,\"auto_next_delay_frames\":999,"
        "\"show_player_level_side_window\":true}", parsed));
    CHECK(!parse_classic_sp_quick_toggles_json(
        "{\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\":1}", parsed));
    CHECK(parsed.auto_next_delay_frames == before.auto_next_delay_frames);
    CHECK(parsed.paused == before.paused);

    // Clamping & overflow safety.
    step_sp_auto_next_delay(parsed, std::numeric_limits<int>::max());
    CHECK(parsed.auto_next_delay_frames == kMaxSpAutoNextDelayFrames);
    step_sp_auto_next_delay(parsed, std::numeric_limits<int>::min());
    CHECK(parsed.auto_next_delay_frames == kMinSpAutoNextDelayFrames);
    CHECK(is_valid_classic_sp_quick_toggles(parsed));
    parsed.auto_next_delay_frames = 5u;
    CHECK(!is_valid_classic_sp_quick_toggles(parsed));
    clamp_sp_quick_toggles(parsed);
    CHECK(is_valid_classic_sp_quick_toggles(parsed));
    CHECK(parsed.auto_next_delay_frames == kMinSpAutoNextDelayFrames);
}

void test_back_navigation_contract_wishlist_6() {
    const auto contract = verify_classic_sp_back_nav_contract();
    CHECK(contract.all_paths_verified);
    CHECK(contract.tested_paths == 6u);
    CHECK(contract.stuck_screen_count == 0u);
    CHECK(contract.title_settings_continue_back_ok);
    CHECK(contract.title_mods_continue_back_ok);
    CHECK(contract.pause_mods_continue_back_ok);
    CHECK(contract.pause_settings_apply_back_ok);
    CHECK(contract.arabic_rtl_nav_back_ok);
    CHECK(contract.frontend_shell_back_ok);

    // Explicit step-by-step trace of Wishlist #6:
    // Enter Modifications -> select Continue -> Apply -> Back -> Back -> Title.
    ClassicSpBackNavStateMachine nav(ClassicSpNavScreen::title);
    nav.dispatch(ClassicSpNavCommand::open_mod_browser);
    CHECK(nav.current_screen() == ClassicSpNavScreen::mod_browser);
    nav.dispatch(ClassicSpNavCommand::select_mod_continue);
    CHECK(nav.current_screen() == ClassicSpNavScreen::mod_apply_confirm);
    const auto applied = nav.dispatch(ClassicSpNavCommand::apply_mods);
    CHECK(applied.mods_applied);
    CHECK(nav.can_navigate_back());
    CHECK(nav.dispatch(ClassicSpNavCommand::back).screen == ClassicSpNavScreen::mod_browser);
    CHECK(nav.dispatch(ClassicSpNavCommand::back).screen == ClassicSpNavScreen::title);
}

void test_trilingual_accessibility_legends_and_badges() {
    CHECK(clamp_classic_language(static_cast<ClassicLanguage>(99)) == ClassicLanguage::english);
    CHECK(clamp_classic_sp_nav_screen(static_cast<ClassicSpNavScreen>(99)) == ClassicSpNavScreen::title);

    ClassicSpBackNavStateMachine nav(ClassicSpNavScreen::title);
    nav.set_language(ClassicLanguage::arabic);
    CHECK(nav.is_rtl());
    nav.set_language(static_cast<ClassicLanguage>(200));
    CHECK(nav.language() == ClassicLanguage::english);
    CHECK(!nav.is_rtl());

    // All 11 badge kinds across EN / AR (visual & logical) / JA.
    for (int b = 0; b <= static_cast<int>(ClassicSpBadgeKind::windowed); ++b) {
        const auto kind = static_cast<ClassicSpBadgeKind>(b);
        const std::string en = format_classic_sp_badge(kind, ClassicLanguage::english, true);
        const std::string ar_vis = format_classic_sp_badge(kind, ClassicLanguage::arabic, true);
        const std::string ar_log = format_classic_sp_badge(kind, ClassicLanguage::arabic, false);
        const std::string ja = format_classic_sp_badge(kind, ClassicLanguage::japanese, true);
        CHECK(!en.empty() && !ar_vis.empty() && !ar_log.empty() && !ja.empty());
        CHECK(is_valid_utf8(en) && is_valid_utf8(ar_vis) && is_valid_utf8(ar_log) && is_valid_utf8(ja));
        CHECK(ar_log != en && ja != en);
    }

    // All 8 layer badges across EN / AR / JA.
    for (int l = 0; l <= static_cast<int>(ClassicSpLayerKind::sprites); ++l) {
        const auto kind = static_cast<ClassicSpLayerKind>(l);
        const std::string en = format_classic_sp_layer_badge(kind, ClassicLanguage::english, true);
        const std::string ar = format_classic_sp_layer_badge(kind, ClassicLanguage::arabic, true);
        const std::string ja = format_classic_sp_layer_badge(kind, ClassicLanguage::japanese, true);
        CHECK(!en.empty() && !ar.empty() && !ja.empty());
        CHECK(is_valid_utf8(en) && is_valid_utf8(ar) && is_valid_utf8(ja));
        CHECK(ar != en && ja != en);
    }

    // Volume & display badges with clamping + RTL LTR-isolate preservation.
    const std::string vol_ar_log = format_classic_sp_volume_badge(150u, false, ClassicLanguage::arabic, false);
    CHECK(vol_ar_log.find("100%") != std::string::npos);
    CHECK(vol_ar_log.find("\xE2\x81\xA6") != std::string::npos);
    CHECK(vol_ar_log.find("\xE2\x81\xA9") != std::string::npos);
    CHECK(is_valid_utf8(vol_ar_log));

    const std::string vol_en_muted = format_classic_sp_volume_badge(40u, true, ClassicLanguage::english, true);
    CHECK(vol_en_muted.find("40%") != std::string::npos);
    CHECK(vol_en_muted.find("Muted") != std::string::npos);

    const std::string disp_ar_log = format_classic_sp_display_badge(
        ClassicAspectMode::aspect_16_9, 9, true, ClassicLanguage::arabic, false);
    CHECK(disp_ar_log.find("16:9 4x") != std::string::npos);
    CHECK(disp_ar_log.find("\xE2\x81\xA6") != std::string::npos);
    CHECK(is_valid_utf8(disp_ar_log));

    // Accessibility legend across all 8 screens and all 3 languages.
    for (int s = 0; s <= static_cast<int>(ClassicSpNavScreen::mod_apply_confirm); ++s) {
        const auto scr = static_cast<ClassicSpNavScreen>(s);
        const auto leg_en = build_classic_sp_accessibility_legend(scr, ClassicLanguage::english, true);
        const auto leg_ar_vis = build_classic_sp_accessibility_legend(scr, ClassicLanguage::arabic, true);
        const auto leg_ar_log = build_classic_sp_accessibility_legend(scr, ClassicLanguage::arabic, false);
        const auto leg_ja = build_classic_sp_accessibility_legend(scr, ClassicLanguage::japanese, true);

        CHECK(!leg_en.right_to_left && !leg_ja.right_to_left);
        CHECK(leg_ar_vis.right_to_left && leg_ar_log.right_to_left);
        CHECK(!leg_en.items.empty() && leg_en.items.size() == leg_ar_vis.items.size());
        CHECK(leg_en.items.size() == leg_ja.items.size());
        CHECK(!leg_en.formatted_line.empty() && !leg_ar_vis.formatted_line.empty() && !leg_ja.formatted_line.empty());
        CHECK(is_valid_utf8(leg_en.formatted_line) && is_valid_utf8(leg_ar_vis.formatted_line) &&
              is_valid_utf8(leg_ar_log.formatted_line) && is_valid_utf8(leg_ja.formatted_line));
        CHECK(!leg_en.accessibility_note.empty() && !leg_ar_vis.accessibility_note.empty() && !leg_ja.accessibility_note.empty());
        CHECK(leg_ar_log.formatted_line.find("\xE2\x81\xA6") != std::string::npos);
        // RTL visual reversal puts first logical action on the right (back of vector).
        CHECK(leg_ar_vis.items.back().action == leg_en.items.front().action);
    }
}

void test_self_check_json() {
    const auto rep = run_classic_sp_menu_polish_self_check();
    CHECK(rep.all_checks_passed);
    CHECK(rep.mod_catalog_count >= 3u);
    CHECK(rep.has_classic_mod_kit);
    CHECK(rep.has_rebirth_showcase_kit);
    CHECK(rep.has_asia_cup_story_pack);
    CHECK(rep.trilingual_cards_ok);
    CHECK(rep.quick_toggles_roundtrip_ok);
    CHECK(rep.back_nav_contract_ok);
    const std::string json = run_classic_sp_menu_polish_self_check_json();
    CHECK(json.find("\"schema\":\"captain.classic.sp_menu_polish_self_check.v1\"") != std::string::npos);
    CHECK(json.find("\"all_checks_passed\":true") != std::string::npos);
}

} // namespace

int main() {
    test_mod_and_expansion_browser();
    test_quick_toggles_and_json_atomicity();
    test_back_navigation_contract_wishlist_6();
    test_trilingual_accessibility_legends_and_badges();
    test_self_check_json();
    std::cout << "classic_sp_menu_polish_tests: " << checks << " checks PASS\n";
    return 0;
}
