#pragma once

#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_difficulty_profiles.hpp"
#include "captain/classic_agy_logic_rules.hpp"
#include "captain/classic_agy_mod_manifest.hpp"
#include "captain/classic_agy_mod_roster.hpp"
#include "captain/classic_agy_net_session.hpp"
#include "captain/classic_agy_script_vm.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_localization.hpp"
#include "classic_host_offline_extras.hpp"
#include "classic_host_story.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

struct ClassicModHookInput {
    ClassicDifficulty difficulty = ClassicDifficulty::original;
    std::uint8_t period = 1u;
    std::uint16_t clock_remaining = 0u;
    std::uint8_t home_score = 0u;
    std::uint8_t away_score = 0u;
    std::uint16_t active_stamina = 0u;
    bool is_fragile_actor = false;
};

struct ClassicModHookResult {
    bool ok = true;
    bool executed = false;
    agy::ScriptHook hook = agy::ScriptHook::on_custom_qol;
    std::uint64_t instructions_used = 0u;
    std::uint64_t effective_budget = 0u;
    agy::ScriptErrorCode error_code = agy::ScriptErrorCode::none;
    std::string error_message{};

    // Snapshot of standard modifier / trigger registers after the hook runs.
    // Effective gameplay modifiers remain locked to identity (0 / 10000) when
    // input.difficulty == ClassicDifficulty::original.
    bool banner_triggered = false;
    std::int64_t banner_code = 0;
    std::int16_t halftime_recovery_bonus_bps = 0;
    std::uint16_t stamina_drain_scale_bps = agy::kDifficultyScaleIdentityBps;

    bool has_notification = false;
    std::string telemetry_summary{};
    std::string banner_message{};
    std::wstring banner_message_wide{};
};

class ClassicHostModManager {
public:
    static constexpr std::uint64_t kDefaultScriptInstructionBudget = 10000u;
    static constexpr std::uint64_t kMaxScriptInstructionBudget = 10000u;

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

        if (!manifest.layers.rules_path.empty()) {
            const auto rules_json = read_utf8_file(resolve_file(manifest.layers.rules_path));
            const auto parsed = parse_classic_logic_ruleset_json(rules_json);
            if (!parsed.ok) {
                throw std::runtime_error("Invalid mod ruleset: " + parsed.error);
            }
            next_rules = parsed.ruleset;
        }

        agy::ScriptHookRegistry next_script_registry{};
        agy::ScriptContext next_script_context{};
        bool next_has_scripts = false;
        const std::filesystem::path effective_root = mod_root.empty() ? std::filesystem::path(".") : mod_root;
        std::error_code scripts_ec{};
        const auto scripts_probe = effective_root / "scripts.json";
        if (std::filesystem::symlink_status(scripts_probe, scripts_ec).type() != std::filesystem::file_type::not_found) {
            const auto resolved_scripts = resolve_safe_classic_mod_asset_path(effective_root, "scripts.json", true);
            const auto scripts_json = read_utf8_file(resolved_scripts);
            std::string script_error;
            if (!compile_and_validate_scripts(scripts_json, next_script_registry, next_script_context, &script_error)) {
                throw std::runtime_error("Invalid mod scripts (" + resolved_scripts.u8string() + "): " + script_error);
            }
            next_has_scripts = true;
        }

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

        if (next_shader) {
            extras.set_shader_preset(*next_shader);
        }
        manifest_ = std::move(manifest);
        overlay_ = std::move(next_overlay);
        en_names_ = std::move(next_en);
        ar_names_ = std::move(next_ar);
        ja_names_ = std::move(next_ja);
        ruleset_ = std::move(next_rules);
        script_registry_ = std::move(next_script_registry);
        script_context_ = std::move(next_script_context);
        has_scripts_ = next_has_scripts;
        mod_root_ = std::move(mod_root);
        has_mod_ = true;
    }

    bool load_scripts_json(std::string_view json_text, std::string* error_out = nullptr) {
        agy::ScriptHookRegistry next_registry{};
        agy::ScriptContext next_context{};
        if (!compile_and_validate_scripts(json_text, next_registry, next_context, error_out)) {
            return false;
        }
        script_registry_ = std::move(next_registry);
        script_context_ = std::move(next_context);
        has_scripts_ = true;
        return true;
    }

    void load_scripts_file(const std::filesystem::path& scripts_path) {
        const auto json_text = read_utf8_file(scripts_path);
        std::string error;
        if (!load_scripts_json(json_text, &error)) {
            throw std::runtime_error("Invalid mod scripts (" + scripts_path.u8string() + "): " + error);
        }
    }

    void clear_scripts() noexcept {
        script_registry_ = agy::ScriptHookRegistry{};
        script_context_ = agy::ScriptContext{};
        has_scripts_ = false;
    }

    bool has_mod() const noexcept { return has_mod_; }
    bool has_scripts() const noexcept { return has_scripts_; }
    std::uint64_t script_fingerprint() const noexcept {
        return has_scripts_ ? script_registry_.fingerprint() : 0u;
    }
    const agy::ModPackManifest& manifest() const noexcept { return manifest_; }
    const agy::ModOverlayManager& overlay() const noexcept { return overlay_; }
    const std::optional<ClassicLogicRuleset>& ruleset() const noexcept { return ruleset_; }
    const std::filesystem::path& mod_root() const noexcept { return mod_root_; }
    const agy::ScriptHookRegistry& script_registry() const noexcept { return script_registry_; }
    const agy::ScriptContext& script_context() const noexcept { return script_context_; }

    std::optional<std::int64_t> read_script_register(std::string_view name) const noexcept {
        if (!has_scripts_) {
            return std::nullopt;
        }
        return read_register_from(script_context_, name);
    }

    bool write_script_register(std::string_view name, std::int64_t value, std::string* error_out = nullptr) {
        if (!has_scripts_) {
            if (error_out) *error_out = "No script pack loaded";
            return false;
        }
        for (std::size_t i = 0u; i < script_context_.variables.size(); ++i) {
            const auto& var = script_context_.variables[i];
            if (var.name != name) {
                continue;
            }
            if (!var.writable) {
                if (error_out) *error_out = "Script register is read-only: " + std::string(name);
                return false;
            }
            if (var.type == agy::ScriptType::boolean && value != 0 && value != 1) {
                if (error_out) *error_out = "Boolean script register requires 0 or 1";
                return false;
            }
            if (value < var.minimum || value > var.maximum) {
                if (error_out) *error_out = "Script register value out of bounds: " + std::string(name);
                return false;
            }
            script_context_.values[i] = value;
            if (error_out) error_out->clear();
            return true;
        }
        if (error_out) *error_out = "Unknown script register: " + std::string(name);
        return false;
    }

    void reset_script_registers() {
        if (!has_scripts_) {
            return;
        }
        agy::ScriptContext fresh{};
        agy::ScriptError err{};
        if (agy::make_script_context(script_registry_.variables(), fresh, err)) {
            script_context_ = std::move(fresh);
        }
    }

    ClassicModHookResult run_match_hook(
        agy::ScriptHook hook,
        const ClassicModHookInput& input = {},
        std::uint64_t requested_budget = kDefaultScriptInstructionBudget) {
        ClassicModHookResult result{};
        result.hook = hook;
        result.effective_budget = (std::min)(requested_budget, kMaxScriptInstructionBudget);

        const std::string_view hook_name = agy::script_hook_name(hook);
        if (hook_name.empty()) {
            result.ok = false;
            result.error_code = agy::ScriptErrorCode::context;
            result.error_message = "Unknown gameplay hook";
            return result;
        }
        if (!has_scripts_) {
            return result;
        }

        agy::ScriptContext candidate = script_context_;
        sync_input_register(candidate, "difficulty_id", static_cast<std::int64_t>(input.difficulty));
        sync_input_register(candidate, "match_period", static_cast<std::int64_t>(input.period));
        sync_input_register(candidate, "clock_remaining", static_cast<std::int64_t>(input.clock_remaining));
        sync_input_register(candidate, "home_score", static_cast<std::int64_t>(input.home_score));
        sync_input_register(candidate, "away_score", static_cast<std::int64_t>(input.away_score));
        sync_input_register(candidate, "active_stamina", static_cast<std::int64_t>(input.active_stamina));
        sync_input_register(candidate, "is_fragile_actor", input.is_fragile_actor ? 1 : 0);
        clear_writable_pulse_register(candidate, "banner_triggered");

        const std::vector<std::int64_t> pre_values = candidate.values;
        const agy::ScriptRunResult vm_result =
            script_registry_.run(hook, candidate, result.effective_budget);
        result.instructions_used = vm_result.instructions;

        if (!vm_result.ok) {
            result.ok = false;
            result.error_code = vm_result.error.code;
            result.error_message = vm_result.error.message;
            result.telemetry_summary =
                "[mod:" + mod_label_utf8() + "] hook=" + std::string(hook_name) +
                " error=" + result.error_message +
                " instructions=" + std::to_string(result.instructions_used) +
                "/" + std::to_string(result.effective_budget);
            return result;
        }

        script_context_ = std::move(candidate);
        result.ok = true;
        result.executed = (vm_result.instructions > 0u);

        bool banner_code_changed = false;
        bool halftime_bonus_changed = false;
        bool drain_scale_changed = false;
        std::string changes_text;

        for (std::size_t i = 0u; i < script_context_.variables.size(); ++i) {
            if (script_context_.values[i] == pre_values[i]) {
                continue;
            }
            const auto& var = script_context_.variables[i];
            if (var.name == "banner_code") {
                banner_code_changed = true;
            } else if (var.name == "halftime_recovery_bonus_bps") {
                halftime_bonus_changed = true;
            } else if (var.name == "stamina_drain_scale_bps") {
                drain_scale_changed = true;
            }
            if (!changes_text.empty()) {
                changes_text += ',';
            }
            changes_text += var.name + ":" +
                format_register_value(var.type, pre_values[i]) + "->" +
                format_register_value(var.type, script_context_.values[i]);
        }

        result.banner_triggered =
            (read_register_from(script_context_, "banner_triggered").value_or(0) != 0);
        result.banner_code =
            read_register_from(script_context_, "banner_code").value_or(0);

        const std::int64_t raw_halftime_bonus = std::clamp<std::int64_t>(
            read_register_from(script_context_, "halftime_recovery_bonus_bps").value_or(0),
            agy::kMinHalftimeRecoveryBonusBps,
            agy::kMaxHalftimeRecoveryBonusBps);
        const std::int64_t raw_drain_scale = std::clamp<std::int64_t>(
            read_register_from(script_context_, "stamina_drain_scale_bps").value_or(agy::kDifficultyScaleIdentityBps),
            agy::kMinStaminaDrainBps,
            agy::kMaxStaminaDrainBps);

        const bool is_original = (input.difficulty == ClassicDifficulty::original);
        if (is_original) {
            result.halftime_recovery_bonus_bps = 0;
            result.stamina_drain_scale_bps = agy::kDifficultyScaleIdentityBps;
        } else {
            result.halftime_recovery_bonus_bps = static_cast<std::int16_t>(raw_halftime_bonus);
            result.stamina_drain_scale_bps = static_cast<std::uint16_t>(raw_drain_scale);
        }

        if (result.executed) {
            result.telemetry_summary =
                "[mod:" + mod_label_utf8() + "] hook=" + std::string(hook_name) +
                " instructions=" + std::to_string(result.instructions_used) +
                "/" + std::to_string(result.effective_budget);
            if (!changes_text.empty()) {
                result.telemetry_summary += " changes=[" + changes_text + "]";
            }
            if (is_original &&
                (raw_halftime_bonus != 0 || raw_drain_scale != agy::kDifficultyScaleIdentityBps)) {
                result.telemetry_summary += " (modifiers locked in Original)";
            }
        }

        const bool modifier_triggered = !is_original && (
            (halftime_bonus_changed && result.halftime_recovery_bonus_bps != 0) ||
            (drain_scale_changed && result.stamina_drain_scale_bps != agy::kDifficultyScaleIdentityBps));
        result.has_notification =
            result.banner_triggered ||
            (banner_code_changed && result.banner_code > 0) ||
            modifier_triggered;

        if (result.has_notification) {
            result.banner_message = format_hook_banner_utf8(result);
            result.banner_message_wide = format_hook_banner(result, ClassicLanguage::english);
        }
        return result;
    }

    std::wstring format_hook_banner(const ClassicModHookResult& result, ClassicLanguage lang) const {
        if (!result.has_notification) {
            return {};
        }
        std::wstring title = active_mod_title(lang);
        if (title.empty()) {
            title = classic_story_utf8_to_wide(mod_label_utf8());
        }
        std::wstring out = L"[" + title + L"] " + localized_hook_label(result.hook, lang);
        if (result.banner_code > 0) {
            out += L" #" + std::to_wstring(result.banner_code);
        }
        if (result.halftime_recovery_bonus_bps != 0) {
            out += L" (";
            if (result.halftime_recovery_bonus_bps > 0) {
                out += L"+";
            }
            out += std::to_wstring(result.halftime_recovery_bonus_bps) + L" bps)";
        }
        return out;
    }

    // Computes new stamina after halftime/pre-ET recovery.
    // ClassicOriginal (profile.id == original) is strictly untouched: exact ROM
    // shift formula (max >> 3 normal, max >> 4 fragile at halftime; one shift
    // less at pre-ET), ignoring mod rulesets and script modifiers.
    std::uint16_t compute_halftime_stamina_recovery(
        std::uint16_t current_stamina,
        std::uint16_t max_stamina,
        const agy::DifficultyProfile& profile,
        bool is_fragile_actor = false,
        std::uint8_t period = 1u) const noexcept {
        if (period != 1u && period != 2u) {
            return current_stamina;
        }
        const unsigned shift = static_cast<unsigned>(
            (is_fragile_actor ? 4u : 3u) - (period == 2u ? 1u : 0u));
        const std::uint16_t original_base_recovery = static_cast<std::uint16_t>(max_stamina >> shift);

        if (profile.id == agy::DifficultyProfileId::original) {
            const std::uint32_t restored =
                static_cast<std::uint32_t>(current_stamina) +
                static_cast<std::uint32_t>(original_base_recovery);
            return static_cast<std::uint16_t>(
                (std::min)(restored, static_cast<std::uint32_t>(max_stamina)));
        }

        std::uint16_t scaled_base_recovery = original_base_recovery;
        if (has_mod_ && ruleset_ && ruleset_->halftime_recovery_percent != 100u) {
            const std::uint32_t scaled =
                (static_cast<std::uint32_t>(original_base_recovery) *
                 static_cast<std::uint32_t>(ruleset_->halftime_recovery_percent)) / 100u;
            scaled_base_recovery = static_cast<std::uint16_t>(
                (std::min)(scaled, static_cast<std::uint32_t>(max_stamina)));
        }

        agy::DifficultyProfile effective_profile = profile;
        if (has_scripts_) {
            if (const auto script_bonus = read_register_from(script_context_, "halftime_recovery_bonus_bps")) {
                const std::int64_t combined =
                    static_cast<std::int64_t>(effective_profile.modifiers.halftime_recovery_bonus_bps) +
                    *script_bonus;
                effective_profile.modifiers.halftime_recovery_bonus_bps = static_cast<std::int16_t>(
                    std::clamp<std::int64_t>(
                        combined,
                        agy::kMinHalftimeRecoveryBonusBps,
                        agy::kMaxHalftimeRecoveryBonusBps));
            }
        }
        return agy::apply_halftime_recovery(
            current_stamina, max_stamina, scaled_base_recovery, effective_profile);
    }

    std::uint16_t compute_halftime_stamina_recovery(
        std::uint16_t current_stamina,
        std::uint16_t max_stamina,
        ClassicDifficulty difficulty,
        bool is_fragile_actor = false,
        std::uint8_t period = 1u) const noexcept {
        return compute_halftime_stamina_recovery(
            current_stamina,
            max_stamina,
            agy::builtin_difficulty_profile(to_profile_id(difficulty)),
            is_fragile_actor,
            period);
    }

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

    static bool compile_and_validate_scripts(
        std::string_view json_text,
        agy::ScriptHookRegistry& out_registry,
        agy::ScriptContext& out_context,
        std::string* error_out) {
        agy::ScriptPack pack{};
        agy::ScriptError script_err{};
        if (!agy::script_pack_from_json(json_text, pack, script_err)) {
            if (error_out) *error_out = script_err.message;
            return false;
        }
        for (const auto& entry : pack.scripts) {
            agy::ScriptProgram compiled{};
            if (!agy::compile_script(entry.source, pack.variables, compiled, script_err) ||
                !agy::validate_script_bytecode(compiled, script_err)) {
                if (error_out) {
                    *error_out = "Script '" + entry.id + "': " + script_err.message;
                }
                return false;
            }
        }
        agy::ScriptHookRegistry next_registry{};
        if (!next_registry.load(pack, script_err)) {
            if (error_out) *error_out = script_err.message;
            return false;
        }
        agy::ScriptContext next_context{};
        if (!agy::make_script_context(next_registry.variables(), next_context, script_err)) {
            if (error_out) *error_out = script_err.message;
            return false;
        }
        out_registry = std::move(next_registry);
        out_context = std::move(next_context);
        if (error_out) error_out->clear();
        return true;
    }

    static constexpr agy::DifficultyProfileId to_profile_id(ClassicDifficulty difficulty) noexcept {
        switch (difficulty) {
        case ClassicDifficulty::story: return agy::DifficultyProfileId::story;
        case ClassicDifficulty::hard: return agy::DifficultyProfileId::hard;
        case ClassicDifficulty::original:
        default: return agy::DifficultyProfileId::original;
        }
    }

    static std::optional<std::int64_t> read_register_from(
        const agy::ScriptContext& ctx, std::string_view name) noexcept {
        for (std::size_t i = 0u; i < ctx.variables.size(); ++i) {
            if (ctx.variables[i].name == name) {
                return ctx.values[i];
            }
        }
        return std::nullopt;
    }

    static void sync_input_register(
        agy::ScriptContext& ctx, std::string_view name, std::int64_t value) noexcept {
        for (std::size_t i = 0u; i < ctx.variables.size(); ++i) {
            if (ctx.variables[i].name != name) {
                continue;
            }
            const auto& var = ctx.variables[i];
            std::int64_t clamped = std::clamp(value, var.minimum, var.maximum);
            if (var.type == agy::ScriptType::boolean) {
                clamped = std::clamp<std::int64_t>(clamped != 0 ? 1 : 0, var.minimum, var.maximum);
            }
            ctx.values[i] = clamped;
            return;
        }
    }

    static void clear_writable_pulse_register(
        agy::ScriptContext& ctx, std::string_view name) noexcept {
        for (std::size_t i = 0u; i < ctx.variables.size(); ++i) {
            if (ctx.variables[i].name == name && ctx.variables[i].writable) {
                ctx.values[i] = std::clamp<std::int64_t>(
                    0, ctx.variables[i].minimum, ctx.variables[i].maximum);
                return;
            }
        }
    }

    static std::string format_register_value(agy::ScriptType type, std::int64_t value) {
        if (type == agy::ScriptType::boolean) {
            return value != 0 ? "true" : "false";
        }
        if (type == agy::ScriptType::basis_points) {
            return std::to_string(value) + "bp";
        }
        return std::to_string(value);
    }

    std::string mod_label_utf8() const {
        if (has_mod_ && !manifest_.pack_id.empty()) {
            return manifest_.pack_id;
        }
        return "custom-scripts";
    }

    std::string format_hook_banner_utf8(const ClassicModHookResult& result) const {
        std::string title;
        if (has_mod_) {
            const auto picked = manifest_.title.pick("en");
            title = picked.empty() ? manifest_.pack_id : std::string(picked);
        } else {
            title = "Mod Script";
        }
        std::string out = "[" + title + "] " + std::string(agy::script_hook_name(result.hook));
        if (result.banner_code > 0) {
            out += " #" + std::to_string(result.banner_code);
        }
        if (result.halftime_recovery_bonus_bps != 0) {
            out += " (";
            if (result.halftime_recovery_bonus_bps > 0) {
                out += '+';
            }
            out += std::to_string(result.halftime_recovery_bonus_bps) + " bps)";
        }
        return out;
    }

    static std::wstring localized_hook_label(agy::ScriptHook hook, ClassicLanguage lang) {
        switch (hook) {
        case agy::ScriptHook::on_kickoff:
            return std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang,
                L"Kickoff hook",
                L"\u0631\u0643\u0644\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629",
                L"\u30AD\u30C3\u30AF\u30AA\u30D5"));
        case agy::ScriptHook::on_halftime:
            return std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang,
                L"Halftime hook",
                L"\u0627\u0633\u062A\u0631\u0627\u062D\u0629 \u0627\u0644\u0634\u0648\u0637",
                L"\u30CF\u30FC\u30D5\u30BF\u30A4\u30E0"));
        case agy::ScriptHook::on_goal:
            return std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang,
                L"Goal hook",
                L"\u0647\u062F\u0641",
                L"\u30B4\u30FC\u30EB"));
        case agy::ScriptHook::on_stamina_tick:
            return std::wstring(ClassicHostOfflineExtras::extras_pick(
                lang,
                L"Stamina hook",
                L"\u0645\u0639\u062F\u0644 \u0627\u0644\u0644\u064A\u0627\u0642\u0629",
                L"\u30B9\u30BF\u30DF\u30CA"));
        default:
            return classic_story_utf8_to_wide(agy::script_hook_name(hook));
        }
    }

    bool has_mod_ = false;
    bool has_scripts_ = false;
    agy::ModPackManifest manifest_{};
    agy::ModOverlayManager overlay_{};
    ClassicNameBankOverride en_names_{};
    ClassicNameBankOverride ar_names_{};
    ClassicNameBankOverride ja_names_{};
    std::optional<ClassicLogicRuleset> ruleset_{};
    agy::ScriptHookRegistry script_registry_{};
    agy::ScriptContext script_context_{};
    std::filesystem::path mod_root_{};
};

} // namespace captain
