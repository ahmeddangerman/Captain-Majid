#pragma once

#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_logic_rules.hpp"
#include "captain/classic_agy_mod_manifest.hpp"
#include "captain/classic_agy_mod_roster.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_localization.hpp"
#include "classic_host_offline_extras.hpp"
#include "classic_host_story.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace captain {

class ClassicHostModManager {
public:
    void load_mod_pack(const std::filesystem::path& path_or_dir,
                       ClassicHostStoryController& story,
                       ClassicAudioMixer& audio,
                       ClassicHostOfflineExtras& extras,
                       std::optional<ClassicSpritePackRenderer>& sprites) {
        std::filesystem::path manifest_path;
        std::filesystem::path mod_root;
        if (std::filesystem::is_directory(path_or_dir)) {
            mod_root = path_or_dir;
            if (std::filesystem::exists(mod_root / "manifest.json")) {
                manifest_path = mod_root / "manifest.json";
            } else if (std::filesystem::exists(mod_root / "mod_manifest.json")) {
                manifest_path = mod_root / "mod_manifest.json";
            } else {
                throw std::runtime_error("Mod directory missing manifest.json: " + mod_root.u8string());
            }
        } else {
            manifest_path = path_or_dir;
            mod_root = manifest_path.parent_path();
        }

        const auto json_text = read_utf8_file(manifest_path);
        agy::ModPackManifest manifest{};
        std::string error;
        if (!agy::parse_manifest_json(json_text, manifest, error) ||
            !agy::validate_manifest(manifest, error)) {
            throw std::runtime_error("Invalid mod manifest (" + manifest_path.u8string() + "): " + error);
        }

        agy::ModOverlayManager next_overlay{};
        if (!next_overlay.mount_pack(manifest, 100, true, error)) {
            throw std::runtime_error("Cannot mount mod manifest: " + error);
        }

        ClassicNameBankOverride next_en{}, next_ar{}, next_ja{};
        std::optional<ClassicLogicRuleset> next_rules{};
        std::optional<ClassicShaderPreset> next_shader{};

        const auto resolve_file = [&](std::string_view rel) -> std::filesystem::path {
            return resolve_safe_classic_mod_asset_path(mod_root, rel, true);
        };

        if (!manifest.layers.dialogue_path.empty()) {
            story.load_story_pack(resolve_file(manifest.layers.dialogue_path));
        }
        if (!manifest.layers.events_path.empty()) {
            story.load_trigger_pack(resolve_file(manifest.layers.events_path));
        }
        if (!manifest.layers.audio_path.empty()) {
            const auto audio_rel = manifest.layers.audio_path;
            std::filesystem::path resolved_audio;
            if (is_safe_classic_mod_relative_path(audio_rel) &&
                std::filesystem::is_directory(mod_root / audio_rel)) {
                resolved_audio = resolve_safe_classic_mod_asset_path(mod_root, audio_rel, false);
                audio.load_audio_pack_from_directory(resolved_audio);
            } else {
                resolved_audio = resolve_file(audio_rel);
                audio.load_audio_pack(resolved_audio);
            }
        }
        if (!manifest.layers.sprites_path.empty()) {
            const auto sprite_path = resolve_file(manifest.layers.sprites_path);
            if (!sprites) {
                sprites.emplace();
            }
            sprites->load_manifest_file(sprite_path);
        }
        if (!manifest.layers.shader_path.empty()) {
            const auto shader_json = read_utf8_file(resolve_file(manifest.layers.shader_path));
            if (shader_json.find("\"presets\"") != std::string::npos) {
                const auto shader_manifest = parse_classic_shader_manifest_json(shader_json);
                validate_classic_shader_manifest(shader_manifest);
                for (const auto& candidate : shader_manifest.presets) {
                    if (candidate.name == shader_manifest.active_preset) {
                        next_shader = candidate;
                        break;
                    }
                }
                if (!next_shader && !shader_manifest.presets.empty()) {
                    next_shader = shader_manifest.presets.front();
                }
            } else {
                auto parsed = parse_classic_shader_preset_json(shader_json);
                validate_classic_shader_preset(parsed);
                next_shader = std::move(parsed);
            }
        }
        if (!manifest.layers.roster_path.empty()) {
            const auto roster_json = read_utf8_file(resolve_file(manifest.layers.roster_path));
            const auto roster_pack = parse_classic_mod_pack_json(roster_json);
            for (const auto& player : roster_pack.players) {
                if (!player.display_name.en.empty()) {
                    next_en[player.actor_id] = classic_story_utf8_to_wide(player.display_name.en);
                }
                if (!player.display_name.ar.empty()) {
                    next_ar[player.actor_id] = classic_story_utf8_to_wide(player.display_name.ar);
                } else if (!player.display_name.ja.empty()) {
                    next_ar[player.actor_id] = classic_story_utf8_to_wide(player.display_name.ja);
                }
                if (!player.display_name.ja.empty()) {
                    next_ja[player.actor_id] = classic_story_utf8_to_wide(player.display_name.ja);
                }
            }
        }
        if (!manifest.layers.rules_path.empty()) {
            const auto rules_json = read_utf8_file(resolve_file(manifest.layers.rules_path));
            const auto parsed = parse_classic_logic_ruleset_json(rules_json);
            if (!parsed.ok) {
                throw std::runtime_error("Invalid mod ruleset: " + parsed.error);
            }
            next_rules = parsed.ruleset;
        }

        if (next_shader) {
            extras.set_shader_preset(*next_shader);
        }
        manifest_ = std::move(manifest);
        overlay_ = std::move(next_overlay);
        en_names_ = std::move(next_en);
        ar_names_ = std::move(next_ar);
        ja_names_ = std::move(next_ja);
        ruleset_ = std::move(next_rules);
        mod_root_ = std::move(mod_root);
        has_mod_ = true;
    }

    bool has_mod() const noexcept { return has_mod_; }
    const agy::ModPackManifest& manifest() const noexcept { return manifest_; }
    const agy::ModOverlayManager& overlay() const noexcept { return overlay_; }
    const std::optional<ClassicLogicRuleset>& ruleset() const noexcept { return ruleset_; }
    const std::filesystem::path& mod_root() const noexcept { return mod_root_; }

    const ClassicNameBankOverride* name_overrides(ClassicLanguage lang) const noexcept {
        if (!has_mod_) {
            return nullptr;
        }
        switch (lang) {
        case ClassicLanguage::arabic:
            return ar_names_.empty() ? nullptr : &ar_names_;
        case ClassicLanguage::japanese:
            return ja_names_.empty() ? nullptr : &ja_names_;
        case ClassicLanguage::english:
        default:
            return en_names_.empty() ? nullptr : &en_names_;
        }
    }

    std::wstring active_mod_title(ClassicLanguage lang) const {
        if (!has_mod_) {
            return {};
        }
        const std::string_view code = lang == ClassicLanguage::arabic ? "ar"
            : lang == ClassicLanguage::japanese ? "ja"
            : "en";
        const auto picked = manifest_.title.pick(code);
        return classic_story_utf8_to_wide(picked.empty() ? manifest_.pack_id : picked);
    }

private:
    static std::string read_utf8_file(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            throw std::runtime_error("Cannot open mod file: " + path.u8string());
        }
        return std::string{std::istreambuf_iterator<char>(in), {}};
    }

    bool has_mod_ = false;
    agy::ModPackManifest manifest_{};
    agy::ModOverlayManager overlay_{};
    ClassicNameBankOverride en_names_{};
    ClassicNameBankOverride ar_names_{};
    ClassicNameBankOverride ja_names_{};
    std::optional<ClassicLogicRuleset> ruleset_{};
    std::filesystem::path mod_root_{};
};

} // namespace captain
