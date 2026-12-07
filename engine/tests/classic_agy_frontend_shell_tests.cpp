#include "captain/classic_agy_frontend_shell.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

using namespace captain::agy;

namespace {
int checks = 0;
void check(bool value, const char* expression, int line) {
    ++checks;
    if (!value) {
        std::cerr << "frontend line " << line << ": " << expression << '\n';
        std::exit(1);
    }
}
#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)

void focus(FrontEndShell& shell, std::size_t row) {
    while (shell.focused_index() != row) shell.handle_input(NavInput::Down);
}
ShellAction accept_modal(FrontEndShell& shell) {
    CHECK(shell.modal().is_open());
    CHECK(!shell.modal().confirm_selected);
    shell.handle_input(shell.is_rtl() ? NavInput::Right : NavInput::Left);
    CHECK(shell.modal().confirm_selected);
    return shell.handle_input(NavInput::Confirm);
}

void test_settings_persistence() {
    auto settings = make_default_qol_settings();
    CHECK(validate_qol_settings(settings).ok());
    CHECK(parse_qol_settings_kv("# settings\r\nlanguage=ar\r\naspect_ratio=16:9\nmaster_volume=0\n", settings).ok());
    CHECK(settings.is_rtl());
    CHECK(settings.aspect_ratio == AspectRatio::Ratio16x9 && settings.master_volume == 0);
    CHECK(settings.bgm_volume == 75);
    CHECK(parse_qol_settings_json("{\"fast_forward\":4,\"cutscene_skip\":\"always\",\"auto_save\":false,\"input_deadzone_percent\":50}", settings).ok());
    CHECK(settings.fast_forward == FastForwardSpeed::X4 && !settings.auto_save);
    CHECK(settings.input_deadzone_percent == 50);
    settings.shader_preset_id = "mod.crt-2";
    settings.keybind_profile = "pad_custom";
    auto roundtrip = make_default_qol_settings();
    const auto text = serialize_qol_settings_kv(settings);
    const auto json = serialize_qol_settings_json(settings);
    CHECK(parse_qol_settings_kv(text, roundtrip).ok());
    CHECK(roundtrip == settings);
    CHECK(serialize_qol_settings_kv(roundtrip) == text);
    roundtrip = make_default_qol_settings();
    CHECK(parse_qol_settings_json(json, roundtrip).ok());
    CHECK(roundtrip == settings);
    CHECK(serialize_qol_settings_json(roundtrip) == json);
    CHECK(parse_qol_settings_json("{\"language\":\"\\u0065n\"}", roundtrip).ok());
    CHECK(roundtrip.language == Language::EN);
    const auto before = settings;
    struct Bad { const char* input; SettingsErrorCode error; };
    const Bad kv_cases[] = {
        {"", SettingsErrorCode::EmptyInput}, {"# comment\n \r\n", SettingsErrorCode::EmptyInput},
        {"broken", SettingsErrorCode::SyntaxError}, {"extra=1", SettingsErrorCode::UnknownKey},
        {"language=en\nlanguage=ar", SettingsErrorCode::DuplicateKey},
        {"master_volume=101", SettingsErrorCode::OutOfRange}, {"master_volume=-1", SettingsErrorCode::OutOfRange},
        {"master_volume=99999999999999999999", SettingsErrorCode::OutOfRange},
        {"master_volume=01", SettingsErrorCode::InvalidValue}, {"auto_save=1", SettingsErrorCode::InvalidValue},
        {"fast_forward=3", SettingsErrorCode::InvalidValue}, {"language=AR", SettingsErrorCode::InvalidValue},
        {"shader_preset_id=../unsafe", SettingsErrorCode::InvalidValue},
        {"language=ja\ninput_deadzone_percent=51", SettingsErrorCode::OutOfRange}
    };
    for (const auto& bad : kv_cases) {
        const auto error = parse_qol_settings_kv(bad.input, settings);
        CHECK(error.code == bad.error);
        CHECK(!error.message.empty());
        CHECK(settings == before);
    }
    const auto line_error = parse_qol_settings_kv("# first\n\nlanguage=en\nbgm_volume=101\n", settings);
    CHECK(line_error.line == 4 && line_error.key == "bgm_volume");
    const Bad json_cases[] = {
        {"", SettingsErrorCode::EmptyInput}, {"{}", SettingsErrorCode::EmptyInput},
        {"[]", SettingsErrorCode::SyntaxError}, {"{\"unknown\":1}", SettingsErrorCode::UnknownKey},
        {"{\"language\":\"en\",\"language\":\"ja\"}", SettingsErrorCode::DuplicateKey},
        {"{\"auto_save\":\"false\"}", SettingsErrorCode::InvalidValue},
        {"{\"language\":1}", SettingsErrorCode::InvalidValue},
        {"{\"master_volume\":1.0}", SettingsErrorCode::InvalidValue},
        {"{\"master_volume\":01}", SettingsErrorCode::InvalidValue},
        {"{\"language\":\"en\",}", SettingsErrorCode::SyntaxError},
        {"{\"language\":\"en\"} x", SettingsErrorCode::SyntaxError},
        {"{\"language\":\"\\q\"}", SettingsErrorCode::SyntaxError},
        {"{\"shader_preset_id\":\"\\uD800\"}", SettingsErrorCode::SyntaxError},
        {"{\"master_volume\":null}", SettingsErrorCode::InvalidValue}
    };
    for (const auto& bad : json_cases) {
        const auto error = parse_qol_settings_json(bad.input, settings);
        CHECK(error.code == bad.error);
        CHECK(settings == before);
    }
    settings.language = static_cast<Language>(255);
    settings.aspect_ratio = static_cast<AspectRatio>(255);
    settings.fast_forward = static_cast<FastForwardSpeed>(3);
    settings.cutscene_skip = static_cast<CutsceneSkipPolicy>(255);
    settings.master_volume = 255;
    settings.bgm_volume = 255;
    settings.sfx_volume = 255;
    settings.input_deadzone_percent = 255;
    CHECK(!validate_qol_settings(settings).ok());
    CHECK(serialize_qol_settings_json(settings).empty());
    CHECK(serialize_qol_settings_kv(settings).empty());
    clamp_qol_settings(settings);
    CHECK(validate_qol_settings(settings).ok());
    CHECK(settings.language == Language::EN && settings.master_volume == 100);
    CHECK(settings.bgm_volume == 100 && settings.sfx_volume == 100 && settings.input_deadzone_percent == 50);
    settings.shader_preset_id = "";
    CHECK(!validate_qol_settings(settings).ok());
    settings.shader_preset_id = std::string(65, 'a');
    CHECK(!validate_qol_settings(settings).ok());
}

void test_catalog_and_localization() {
    for (unsigned i = 0; i < kFrontEndScreenCount; ++i) {
        const auto screen = static_cast<FrontEndScreen>(i);
        for (const auto lang : {Language::EN, Language::AR, Language::JA}) {
            CHECK(!screen_title(screen).for_language(lang).empty());
            CHECK(!screen_hint(screen).for_language(lang).empty());
            for (std::size_t row = 0; row < screen_option_count(screen); ++row) {
                const auto entry = screen_option_entry(screen, row);
                CHECK(!entry.label.for_language(lang).empty());
                CHECK(!entry.hint.for_language(lang).empty());
            }
            CHECK(screen_option_entry(screen, screen_option_count(screen)).label.for_language(lang).empty());
        }
    }
    for (std::size_t i = 0; i < kExhibitionTeamCount; ++i) {
        const auto team = exhibition_team_name(i);
        CHECK(!team.en.empty() && !team.ar.empty() && !team.ja.empty());
        if (i > 0) CHECK(team.en != exhibition_team_name(i - 1).en);
    }
    CHECK(exhibition_team_name(kExhibitionTeamCount).en.empty());
    CHECK(screen_option_count(static_cast<FrontEndScreen>(255)) == 0);
    CHECK(screen_title(static_cast<FrontEndScreen>(255)).en.empty());
    for (unsigned i = 1; i <= 4; ++i) {
        const auto kind = static_cast<ModalKind>(i);
        CHECK(!modal_title(kind).ar.empty() && !modal_hint(kind).ja.empty());
    }
    CHECK(!modal_confirm_label().ar.empty() && !modal_cancel_label().ja.empty());
    CHECK(language_label(Language::AR).ar == u8"العربية");
    CHECK(!aspect_ratio_label(AspectRatio::Ratio16x9).ja.empty());
    CHECK(!difficulty_label(Difficulty::Hard).ar.empty());
    CHECK(!fast_forward_label(FastForwardSpeed::X4).ja.empty());
    CHECK(!cutscene_skip_label(CutsceneSkipPolicy::SeenOnly).ar.empty());
    for (const auto lang : {Language::EN, Language::AR, Language::JA}) {
        for (const auto value : {Language::EN, Language::AR, Language::JA}) CHECK(!language_label(value).for_language(lang).empty());
        for (const auto value : {AspectRatio::Ratio4x3, AspectRatio::Ratio16x9}) CHECK(!aspect_ratio_label(value).for_language(lang).empty());
        for (const auto value : {Difficulty::Original, Difficulty::Story, Difficulty::Hard}) CHECK(!difficulty_label(value).for_language(lang).empty());
        for (const auto value : {FastForwardSpeed::X1, FastForwardSpeed::X2, FastForwardSpeed::X4}) CHECK(!fast_forward_label(value).for_language(lang).empty());
        for (const auto value : {CutsceneSkipPolicy::Never, CutsceneSkipPolicy::SeenOnly, CutsceneSkipPolicy::Always}) CHECK(!cutscene_skip_label(value).for_language(lang).empty());
    }
    CHECK(language_label(static_cast<Language>(255)).en.empty());
    CHECK(aspect_ratio_label(static_cast<AspectRatio>(255)).en.empty());
    CHECK(difficulty_label(static_cast<Difficulty>(255)).en.empty());
    CHECK(fast_forward_label(static_cast<FastForwardSpeed>(255)).en.empty());
    CHECK(cutscene_skip_label(static_cast<CutsceneSkipPolicy>(255)).en.empty());
    CHECK(modal_title(ModalKind::None).en.empty());
    CHECK(modal_hint(static_cast<ModalKind>(255)).en.empty());
    CHECK(shader_preset_catalog_size() > 1 && keybind_profile_catalog_size() > 1);
    CHECK(shader_preset_catalog_id(shader_preset_catalog_size()).empty());
    CHECK(keybind_profile_catalog_name(keybind_profile_catalog_size()).empty());
}

void test_navigation_and_actions() {
    FrontEndShell shell;
    CHECK(shell.current_option_count() == 7);
    shell.handle_input(NavInput::Up);
    CHECK(shell.focused_index() == 6);
    shell.handle_input(NavInput::Down);
    CHECK(shell.focused_index() == 0);
    shell.handle_input(NavInput::Confirm);
    CHECK(shell.current_screen() == FrontEndScreen::CampaignMenu && shell.back_stack_depth() == 1);
    CHECK(!shell.handle_input(NavInput::Confirm).has_action());
    CHECK(!shell.handle_input(NavInput::Confirm).has_action()); // Cancel is the safe default.
    CHECK(!shell.modal().is_open());
    shell.handle_input(NavInput::Confirm);
    CHECK(accept_modal(shell).kind == ShellActionKind::StartNewCampaign);
    focus(shell, 1);
    shell.handle_input(NavInput::Left);
    CHECK(shell.selected_save_slot() == kCampaignSaveSlotCount - 1);
    CHECK(shell.handle_input(NavInput::Confirm).payload_index == kCampaignSaveSlotCount - 1);
    for (std::size_t slot = 0; slot < kCampaignSaveSlotCount; ++slot) {
        shell.handle_input(NavInput::Right);
        const auto action = shell.handle_input(NavInput::Confirm);
        CHECK(action.kind == ShellActionKind::ContinueCampaignSlot && action.payload_index == slot);
    }
    focus(shell, 2);
    CHECK(shell.handle_input(NavInput::Confirm).kind == ShellActionKind::OpenPasswordEntry);
    CHECK(shell.navigate_back());
    CHECK(shell.current_screen() == FrontEndScreen::TitleScreen && shell.focused_index() == 0);
    CHECK(!shell.navigate_back());
    shell.navigate_to(static_cast<FrontEndScreen>(255));
    CHECK(shell.current_screen() == FrontEndScreen::TitleScreen);
    shell.handle_input(static_cast<NavInput>(255));
    CHECK(shell.focused_index() == 0);
    shell.navigate_to(FrontEndScreen::ExhibitionSetup);
    shell.navigate_to(FrontEndScreen::ExhibitionSetup);
    CHECK(shell.back_stack_depth() == 1);
    shell.handle_input(NavInput::Left);
    CHECK(shell.exhibition().home_team_index == 33);
    for (std::size_t i = 0; i < kExhibitionTeamCount; ++i) {
        shell.handle_input(NavInput::Right);
        CHECK(shell.exhibition().home_team_index == i);
    }
    focus(shell, 1);
    shell.handle_input(NavInput::Right);
    CHECK(shell.exhibition().away_team_index == 2);
    focus(shell, 2);
    shell.handle_input(NavInput::Right);
    CHECK(shell.exhibition().difficulty == Difficulty::Story);
    focus(shell, 3);
    shell.handle_input(NavInput::Right);
    CHECK(shell.exhibition().aspect_ratio == AspectRatio::Ratio16x9);
    focus(shell, 4);
    shell.handle_input(NavInput::Confirm);
    shell.handle_input(NavInput::Cancel);
    CHECK(!shell.modal().is_open() && shell.current_screen() == FrontEndScreen::ExhibitionSetup);
    shell.handle_input(NavInput::Confirm);
    CHECK(accept_modal(shell).kind == ShellActionKind::LaunchExhibitionMatch);
    shell.navigate_to(FrontEndScreen::OnlineLobbyMenu);
    const ShellActionKind online[] = {ShellActionKind::OnlineHostInvite, ShellActionKind::OnlineJoinInvite,
                                     ShellActionKind::OnlineRandomMatch, ShellActionKind::OnlineSpectate};
    for (std::size_t row = 0; row < 4; ++row) {
        focus(shell, row);
        CHECK(shell.handle_input(NavInput::Confirm).kind == online[row]);
    }
    shell.navigate_to(FrontEndScreen::ReplayTheaterMenu);
    for (std::size_t row = 0; row < kReplaySlotCount; ++row) {
        focus(shell, row);
        const auto action = shell.handle_input(NavInput::Confirm);
        CHECK(action.kind == ShellActionKind::PlayReplaySlot && action.payload_index == row);
    }
    shell.navigate_to(FrontEndScreen::ModManagerMenu);
    for (std::size_t row = 0; row < kModEntryCount; ++row) {
        focus(shell, row);
        const auto before = shell.is_mod_enabled(row);
        const auto action = shell.handle_input(NavInput::Confirm);
        CHECK(action.kind == ShellActionKind::ToggleModPack && action.payload_index == row);
        CHECK(shell.is_mod_enabled(row) != before);
    }
    CHECK(!shell.is_mod_enabled(99));
    shell.reset_to_title();
    CHECK(shell.back_stack_depth() == 0 && shell.focused_index() == 0);
    shell.handle_input(NavInput::Cancel);
    CHECK(accept_modal(shell).kind == ShellActionKind::ExitApplication);
}

void test_settings_rows_and_rtl() {
    FrontEndShell shell;
    shell.navigate_to(FrontEndScreen::SettingsMenu);
    shell.handle_input(NavInput::Right);
    CHECK(shell.is_rtl());
    CHECK(shell.current_title() == screen_title(FrontEndScreen::SettingsMenu).ar);
    CHECK(shell.current_hint() == screen_hint(FrontEndScreen::SettingsMenu).ar);
    CHECK(shell.option_label(0) == screen_option_entry(FrontEndScreen::SettingsMenu, 0).label.ar);
    CHECK(shell.option_hint(0) == screen_option_entry(FrontEndScreen::SettingsMenu, 0).hint.ar);
    shell.handle_input(NavInput::Right); // Mirrored decrement AR -> EN.
    CHECK(!shell.is_rtl());
    focus(shell, 4);
    for (int i = 0; i < 30; ++i) shell.handle_input(NavInput::Right);
    CHECK(shell.settings().master_volume == 100);
    for (int i = 0; i < 30; ++i) shell.handle_input(NavInput::Left);
    CHECK(shell.settings().master_volume == 0);
    for (const std::size_t row : {1u, 2u, 3u, 5u, 6u, 7u, 8u, 9u, 10u, 11u}) {
        const auto before = shell.settings();
        focus(shell, row);
        shell.handle_input(NavInput::Right);
        CHECK(shell.settings() != before);
    }
    focus(shell, 12);
    CHECK(shell.handle_input(NavInput::Confirm).kind == ShellActionKind::ApplySettings);
    auto invalid = shell.settings();
    invalid.sfx_volume = 101;
    const auto before = shell.settings();
    SettingsParseError error{};
    CHECK(!shell.apply_settings(invalid, &error));
    CHECK(!error.ok() && shell.settings() == before);
    CHECK(shell.apply_settings(make_default_qol_settings(), &error));
    CHECK(error.ok());
    focus(shell, 13);
    shell.handle_input(NavInput::Confirm);
    CHECK(accept_modal(shell).kind == ShellActionKind::ResetSettings);
    CHECK(shell.settings() == make_default_qol_settings());
    auto arabic = shell.settings();
    arabic.language = Language::AR;
    CHECK(shell.apply_settings(arabic));
    shell.navigate_to(FrontEndScreen::CampaignMenu);
    focus(shell, 1);
    shell.handle_input(NavInput::Right);
    CHECK(shell.selected_save_slot() == kCampaignSaveSlotCount - 1);
    shell.handle_input(NavInput::Left);
    CHECK(shell.selected_save_slot() == 0);
    focus(shell, 0);
    shell.handle_input(NavInput::Confirm);
    CHECK(accept_modal(shell).kind == ShellActionKind::StartNewCampaign);
    invalid.language = static_cast<Language>(255);
    FrontEndShell normalized(invalid);
    CHECK(validate_qol_settings(normalized.settings()).ok());
}

void test_all_settings_fields_and_bounds() {
    const auto defaults = make_default_qol_settings();
    const auto text = serialize_qol_settings_kv(defaults);
    for (std::size_t start = 0; start < text.size();) {
        const auto end = text.find('\n', start);
        const auto line = text.substr(start, end - start + 1);
        const auto equals = line.find('=');
        const auto key = line.substr(0, equals);
        auto out = defaults;
        CHECK(parse_qol_settings_kv(text + line, out).code == SettingsErrorCode::DuplicateKey);
        CHECK(out == defaults);
        const bool string_value = key == "language" || key == "aspect_ratio" || key == "shader_preset_id" || key == "cutscene_skip" || key == "keybind_profile";
        const auto value = line.substr(equals + 1, line.size() - equals - 2);
        const auto json_field = "\"" + key + "\":" + (string_value ? "\"" + value + "\"" : value);
        CHECK(parse_qol_settings_json("{" + json_field + "," + json_field + "}", out).code == SettingsErrorCode::DuplicateKey);
        CHECK(out == defaults);
        CHECK(parse_qol_settings_json("{" + json_field + "}", out).ok());
        CHECK(out == defaults);
        start = end + 1;
    }
    for (const auto lang : {Language::EN, Language::AR, Language::JA}) {
        for (const auto aspect : {AspectRatio::Ratio4x3, AspectRatio::Ratio16x9}) {
            for (const auto speed : {FastForwardSpeed::X1, FastForwardSpeed::X2, FastForwardSpeed::X4}) {
                for (const auto skip : {CutsceneSkipPolicy::Never, CutsceneSkipPolicy::SeenOnly, CutsceneSkipPolicy::Always}) {
                    auto source = defaults;
                    source.language = lang;
                    source.aspect_ratio = aspect;
                    source.fast_forward = speed;
                    source.cutscene_skip = skip;
                    source.integer_scaling = false;
                    source.auto_save = false;
                    source.shader_preset_id = std::string(64, 'A');
                    auto out = defaults;
                    CHECK(parse_qol_settings_json(serialize_qol_settings_json(source), out).ok());
                    CHECK(out == source);
                    CHECK(parse_qol_settings_kv(serialize_qol_settings_kv(source), out).ok());
                    CHECK(out == source);
                }
            }
        }
    }
    struct VolumeCase { const char* key; std::uint8_t QolSettings::* member; unsigned max; };
    const VolumeCase cases[] = {{"master_volume", &QolSettings::master_volume, 100}, {"bgm_volume", &QolSettings::bgm_volume, 100},
        {"sfx_volume", &QolSettings::sfx_volume, 100}, {"input_deadzone_percent", &QolSettings::input_deadzone_percent, 50}};
    for (const auto& c : cases) {
        for (unsigned value = 0; value <= c.max; ++value) {
            auto out = defaults;
            CHECK(parse_qol_settings_kv(std::string(c.key) + "=" + std::to_string(value), out).ok());
            CHECK(out.*c.member == value);
            CHECK(parse_qol_settings_json("{\"" + std::string(c.key) + "\":" + std::to_string(value) + "}", out).ok());
            CHECK(out.*c.member == value);
        }
        auto out = defaults;
        CHECK(parse_qol_settings_json("{\"language\":\"ar\",\"" + std::string(c.key) + "\":" + std::to_string(c.max + 1u) + "}", out).code == SettingsErrorCode::OutOfRange);
        CHECK(out == defaults);
        out.*c.member = static_cast<std::uint8_t>(c.max + 1u);
        CHECK(validate_qol_settings(out).code == SettingsErrorCode::OutOfRange);
    }
    auto out = defaults;
    const auto json = serialize_qol_settings_json(defaults);
    for (std::size_t i = 0; i < json.size(); ++i) {
        CHECK(!parse_qol_settings_json(std::string_view(json).substr(0, i), out).ok());
        CHECK(out == defaults);
    }
    const std::string embedded_null("language=en\0junk", 16);
    CHECK(!parse_qol_settings_kv(embedded_null, out).ok());
    CHECK(out == defaults);
    CHECK(parse_qol_settings_json("{\n\"language\":\"ar\",\n\"master_volume\":101}", out).line == 3);
    CHECK(out == defaults);
}

void test_every_navigation_route_and_modal_isolation() {
    const FrontEndScreen routes[] = {FrontEndScreen::CampaignMenu, FrontEndScreen::ExhibitionSetup, FrontEndScreen::OnlineLobbyMenu,
        FrontEndScreen::ReplayTheaterMenu, FrontEndScreen::SettingsMenu, FrontEndScreen::ModManagerMenu};
    for (std::size_t row = 0; row < 6; ++row) {
        FrontEndShell shell;
        focus(shell, row);
        shell.handle_input(NavInput::Confirm);
        CHECK(shell.current_screen() == routes[row]);
        CHECK(shell.back_stack().size() == 1 && shell.back_stack()[0] == FrontEndScreen::TitleScreen);
        shell.handle_input(NavInput::Up);
        CHECK(shell.focused_index() == shell.current_option_count() - 1);
        shell.handle_input(NavInput::Confirm); // Every submenu's final row is Back.
        CHECK(shell.current_screen() == FrontEndScreen::TitleScreen && shell.focused_index() == row);
        shell.handle_input(NavInput::Confirm);
        CHECK(shell.focused_index() == shell.current_option_count() - 1); // Remember per-screen focus.
        shell.handle_input(NavInput::Cancel);
        CHECK(shell.current_screen() == FrontEndScreen::TitleScreen);
    }
    for (const auto language : {Language::EN, Language::AR, Language::JA}) {
        auto settings = make_default_qol_settings();
        settings.language = language;
        FrontEndShell shell(settings);
        shell.handle_input(NavInput::Cancel);
        CHECK(shell.current_title() == modal_title(ModalKind::ConfirmExitGame).for_language(language));
        const auto focused = shell.focused_index();
        shell.handle_input(NavInput::Up);
        CHECK(shell.modal().confirm_selected && shell.focused_index() == focused);
        shell.handle_input(NavInput::Down);
        CHECK(!shell.modal().confirm_selected);
        shell.handle_input(NavInput::Cancel);
        CHECK(!shell.modal().is_open());
        shell.handle_input(NavInput::Cancel);
        CHECK(shell.navigate_back()); // Back first dismisses a modal, even on Title.
        CHECK(!shell.modal().is_open());
        focus(shell, 6);
        shell.handle_input(NavInput::Confirm);
        shell.navigate_to(FrontEndScreen::SettingsMenu);
        CHECK(!shell.modal().is_open());
        shell.navigate_to(static_cast<FrontEndScreen>(255));
        CHECK(shell.current_screen() == FrontEndScreen::SettingsMenu);
    }
    FrontEndShell shell;
    shell.navigate_to(FrontEndScreen::SettingsMenu);
    for (const std::size_t row : {4u, 5u, 6u, 10u}) {
        focus(shell, row);
        for (int i = 0; i < 25; ++i) shell.handle_input(NavInput::Left);
        const auto& s = shell.settings();
        CHECK((row == 4 ? s.master_volume : row == 5 ? s.bgm_volume : row == 6 ? s.sfx_volume : s.input_deadzone_percent) == 0);
        for (int i = 0; i < 25; ++i) shell.handle_input(NavInput::Right);
        const auto& max = shell.settings();
        CHECK((row == 4 ? max.master_volume : row == 5 ? max.bgm_volume : row == 6 ? max.sfx_volume : max.input_deadzone_percent) == (row == 10 ? 50 : 100));
    }
    shell.mutable_settings().keybind_profile = "invalid/value";
    focus(shell, 12);
    CHECK(!shell.handle_input(NavInput::Confirm).has_action());
    focus(shell, 13);
    shell.handle_input(NavInput::Confirm);
    CHECK(accept_modal(shell).kind == ShellActionKind::ResetSettings);
    CHECK(shell.settings() == make_default_qol_settings());
}

void test_sprint16_wave_a_trilingual_campaign_and_shell_return_parity() {
    for (const auto language : {Language::EN, Language::AR, Language::JA}) {
        auto settings = make_default_qol_settings();
        settings.language = language;
        FrontEndShell shell(settings);
        CHECK(shell.is_rtl() == (language == Language::AR));
        shell.handle_input(NavInput::Confirm); // TitleScreen -> CampaignMenu
        CHECK(shell.current_screen() == FrontEndScreen::CampaignMenu);
        CHECK(!shell.current_title().empty());
        const std::size_t option_count = shell.current_option_count();
        CHECK(option_count >= 2u);
        for (std::size_t step = 0u; step < option_count; ++step) {
            shell.handle_input(NavInput::Down);
        }
        CHECK(shell.focused_index() == 0u);
        shell.handle_input(NavInput::Cancel);
        CHECK(shell.current_screen() == FrontEndScreen::TitleScreen);
    }
}

void test_sprint16_wave_c_pk_campaign_flow_and_dub_settings_parity() {
    for (const auto language : {Language::EN, Language::AR, Language::JA}) {
        auto settings = make_default_qol_settings();
        settings.language = language;
        settings.master_volume = 85;
        settings.bgm_volume = 60;
        settings.sfx_volume = 90;
        const auto json = serialize_qol_settings_json(settings);
        auto parsed = make_default_qol_settings();
        CHECK(parse_qol_settings_json(json, parsed).ok());
        CHECK(parsed == settings);

        FrontEndShell shell(settings);
        CHECK(shell.is_rtl() == (language == Language::AR));
        shell.navigate_to(FrontEndScreen::SettingsMenu);
        CHECK(shell.current_screen() == FrontEndScreen::SettingsMenu);
        shell.handle_input(NavInput::Cancel);
        CHECK(shell.current_screen() == FrontEndScreen::TitleScreen);
    }
}
void test_sprint16_wave_d_aspect_ratio_and_shell_legend_flow() {
    for (const auto language : {Language::EN, Language::AR, Language::JA}) {
        for (const auto aspect : {AspectRatio::Ratio4x3, AspectRatio::Ratio16x9}) {
            auto settings = make_default_qol_settings();
            settings.language = language;
            settings.aspect_ratio = aspect;
            const auto json = serialize_qol_settings_json(settings);
            auto parsed = make_default_qol_settings();
            CHECK(parse_qol_settings_json(json, parsed).ok());
            CHECK(parsed.aspect_ratio == aspect && parsed.language == language);

            FrontEndShell shell(settings);
            CHECK(shell.is_rtl() == (language == Language::AR));
            shell.navigate_to(FrontEndScreen::ReplayTheaterMenu);
            CHECK(shell.current_screen() == FrontEndScreen::ReplayTheaterMenu && !shell.current_hint().empty());
            shell.handle_input(NavInput::Cancel);
            CHECK(shell.current_screen() == FrontEndScreen::TitleScreen && !shell.current_hint().empty());
        }
    }
}
} // namespace

int main() {
    test_settings_persistence();
    test_catalog_and_localization();
    test_navigation_and_actions();
    test_settings_rows_and_rtl();
    test_all_settings_fields_and_bounds();
    test_every_navigation_route_and_modal_isolation();
    test_sprint16_wave_a_trilingual_campaign_and_shell_return_parity();
    test_sprint16_wave_c_pk_campaign_flow_and_dub_settings_parity();
    test_sprint16_wave_d_aspect_ratio_and_shell_legend_flow();
    std::cout << "frontend: " << checks << " checks passed\n";
}
