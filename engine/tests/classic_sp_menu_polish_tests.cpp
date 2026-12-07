#include "captain/classic_sp_menu_polish.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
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
        }
    }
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
    test_self_check_json();
    std::cout << "classic_sp_menu_polish_tests: " << checks << " checks PASS\n";
    return 0;
}
