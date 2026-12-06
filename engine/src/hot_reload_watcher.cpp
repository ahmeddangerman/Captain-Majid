#include "captain/hot_reload_watcher.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {

bool read_file_bytes_bounded(
    const std::filesystem::path& path,
    std::size_t max_bytes,
    std::vector<std::uint8_t>& out_bytes,
    std::uint64_t& out_mtime_ns,
    std::uint64_t& out_size,
    std::string& out_error) {
    std::error_code ec;
    const std::filesystem::file_status link_status = std::filesystem::symlink_status(path, ec);
    if (ec) {
        out_error = "Cannot stat file: " + path.u8string();
        return false;
    }
    if (link_status.type() == std::filesystem::file_type::symlink) {
        out_error = "Symlink rejected in mod pack: " + path.u8string();
        return false;
    }
    if (!std::filesystem::is_regular_file(link_status)) {
        out_error = "Expected regular file: " + path.u8string();
        return false;
    }

    const std::uintmax_t raw_size = std::filesystem::file_size(path, ec);
    if (ec) {
        out_error = "Cannot query file size: " + path.u8string();
        return false;
    }
    if (raw_size > static_cast<std::uintmax_t>(max_bytes)) {
        out_error = "Mod file exceeds max tracked size limit: " + path.u8string();
        return false;
    }

    const auto ftime = std::filesystem::last_write_time(path, ec);
    if (ec) {
        out_mtime_ns = 0u;
    } else {
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(ftime.time_since_epoch()).count();
        out_mtime_ns = ns >= 0 ? static_cast<std::uint64_t>(ns) : 0u;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        out_error = "Cannot open file for reading: " + path.u8string();
        return false;
    }

    out_size = static_cast<std::uint64_t>(raw_size);
    out_bytes.resize(static_cast<std::size_t>(out_size));
    if (out_size > 0u) {
        in.read(reinterpret_cast<char*>(out_bytes.data()), static_cast<std::streamsize>(out_size));
        if (!in || static_cast<std::uint64_t>(in.gcount()) != out_size) {
            out_bytes.clear();
            out_error = "Incomplete read from mod file: " + path.u8string();
            return false;
        }
    }
    out_error.clear();
    return true;
}

bool bytes_to_utf8_string(const std::vector<std::uint8_t>& bytes, std::string& out_text) {
    out_text.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
}

std::string normalize_rel_path(const std::filesystem::path& rel) {
    return rel.generic_u8string();
}

bool resolve_pack_entry_paths(
    const std::filesystem::path& path_or_dir,
    std::filesystem::path& out_root,
    std::filesystem::path& out_manifest,
    std::string& out_manifest_rel,
    std::string& out_error) {
    std::error_code ec;
    const std::filesystem::file_status st = std::filesystem::symlink_status(path_or_dir, ec);
    if (ec || st.type() == std::filesystem::file_type::not_found) {
        out_error = "Mod pack path does not exist: " + path_or_dir.u8string();
        return false;
    }
    if (st.type() == std::filesystem::file_type::symlink) {
        out_error = "Mod pack path must not be a symlink: " + path_or_dir.u8string();
        return false;
    }

    if (std::filesystem::is_directory(st)) {
        out_root = std::filesystem::weakly_canonical(path_or_dir, ec);
        if (ec) {
            out_root = path_or_dir;
        }
        const std::filesystem::path p1 = out_root / "manifest.json";
        const std::filesystem::path p2 = out_root / "mod_manifest.json";
        if (std::filesystem::exists(p1, ec)) {
            out_manifest = p1;
            out_manifest_rel = "manifest.json";
        } else if (std::filesystem::exists(p2, ec)) {
            out_manifest = p2;
            out_manifest_rel = "mod_manifest.json";
        } else {
            out_error = "Mod pack directory missing manifest.json: " + out_root.u8string();
            return false;
        }
        return true;
    }

    if (!std::filesystem::is_regular_file(st)) {
        out_error = "Mod pack path is neither directory nor regular file: " + path_or_dir.u8string();
        return false;
    }

    const std::filesystem::path parent = path_or_dir.parent_path().empty()
        ? std::filesystem::path(".")
        : path_or_dir.parent_path();
    out_root = std::filesystem::weakly_canonical(parent, ec);
    if (ec) {
        out_root = parent;
    }
    out_manifest_rel = path_or_dir.filename().u8string();
    out_manifest = out_root / path_or_dir.filename();
    return true;
}

bool scripts_affect_gameplay_rules(const agy::ScriptPack& pack) noexcept {
    for (const auto& entry : pack.scripts) {
        if (!entry.enabled) {
            continue;
        }
        if (entry.hook == agy::ScriptHook::on_stamina_tick ||
            entry.hook == agy::ScriptHook::on_halftime ||
            entry.hook == agy::ScriptHook::on_special_check) {
            return true;
        }
    }
    for (const auto& var : pack.variables) {
        if (!var.writable) {
            continue;
        }
        if (var.name == "halftime_recovery_bonus_bps" ||
            var.name == "stamina_drain_scale_bps") {
            return true;
        }
    }
    return false;
}

bool triggers_affect_gameplay_rules(const ClassicEventTriggerGraph& graph) noexcept {
    for (const auto& rule : graph.rules) {
        for (const auto& action : rule.then) {
            if (action.kind == ClassicTriggerActionKind::modify_actor_stat ||
                action.kind == ClassicTriggerActionKind::unlock_or_lock_special_move ||
                action.kind == ClassicTriggerActionKind::force_match_result) {
                return true;
            }
        }
    }
    return false;
}

bool roster_affects_gameplay_rules(const ClassicModPackManifest& roster) noexcept {
    if (roster.target_mode == ClassicModTargetMode::rebirth_mod) {
        return true;
    }
    if (!roster.special_moves.empty() || !roster.teams.empty() || !roster.stage_overrides.empty()) {
        return true;
    }
    return false;
}

bool compute_file_fingerprint(
    const std::filesystem::path& pack_root,
    const std::string& rel_path,
    ModAssetKind kind,
    bool affects_rules,
    std::size_t max_bytes,
    ModFileFingerprint& out_fp,
    std::vector<std::uint8_t>* out_bytes,
    std::string& out_error) {
    if (agy::is_forbidden_pack_extension(rel_path)) {
        out_error = "Forbidden file extension in mod pack: " + rel_path;
        return false;
    }
    std::filesystem::path resolved;
    try {
        resolved = resolve_safe_classic_mod_asset_path(pack_root, rel_path, true);
    } catch (const std::exception& ex) {
        out_error = ex.what();
        return false;
    }

    std::vector<std::uint8_t> local_bytes;
    std::vector<std::uint8_t>& buf = (out_bytes != nullptr) ? *out_bytes : local_bytes;
    std::uint64_t mtime_ns = 0u;
    std::uint64_t file_size = 0u;
    if (!read_file_bytes_bounded(resolved, max_bytes, buf, mtime_ns, file_size, out_error)) {
        return false;
    }

    out_fp.relative_path = rel_path;
    out_fp.kind = kind;
    out_fp.exists = true;
    out_fp.mtime_ns = mtime_ns;
    out_fp.file_size = file_size;
    out_fp.fnv1a_hash = fnv1a_64_bytes(buf.data(), buf.size());
    out_fp.affects_rules = affects_rules;
    return true;
}

std::uint64_t compute_batch_hash(const std::vector<ModFileFingerprint>& files) noexcept {
    std::uint64_t h = kFnv1aOffsetBasis64;
    for (const auto& f : files) {
        h = fnv1a_64_bytes(f.relative_path.data(), f.relative_path.size(), h);
        const std::uint8_t kind_b = static_cast<std::uint8_t>(f.kind);
        h = fnv1a_64_bytes(&kind_b, 1u, h);
        h = fnv1a_64_bytes(&f.file_size, sizeof(f.file_size), h);
        h = fnv1a_64_bytes(&f.fnv1a_hash, sizeof(f.fnv1a_hash), h);
    }
    return h;
}

void collect_candidate_paths(
    const std::filesystem::path& pack_root,
    const std::string& manifest_rel,
    const agy::ModPackManifest* manifest_opt,
    std::vector<std::pair<std::string, ModAssetKind>>& out_candidates) {
    std::set<std::string> seen;
    const auto add_candidate = [&](const std::string& rel, ModAssetKind kind) {
        if (!rel.empty() && seen.insert(rel).second) {
            out_candidates.emplace_back(rel, kind);
        }
    };

    add_candidate(manifest_rel, ModAssetKind::manifest);
    if (manifest_opt != nullptr) {
        add_candidate(manifest_opt->layers.rules_path, ModAssetKind::rules);
        add_candidate(manifest_opt->layers.roster_path, ModAssetKind::roster_override);
        add_candidate(manifest_opt->layers.events_path, ModAssetKind::triggers);
        add_candidate(manifest_opt->layers.dialogue_path, ModAssetKind::story_pack);
        add_candidate(manifest_opt->layers.shader_path, ModAssetKind::shader_preset);
        if (!manifest_opt->layers.audio_path.empty()) {
            std::error_code ec;
            const auto audio_probe = pack_root / std::filesystem::u8path(manifest_opt->layers.audio_path);
            if (std::filesystem::is_directory(audio_probe, ec)) {
                const std::string sub = manifest_opt->layers.audio_path + "/audio_manifest.json";
                if (std::filesystem::exists(pack_root / std::filesystem::u8path(sub), ec)) {
                    add_candidate(sub, ModAssetKind::audio_manifest);
                }
            } else {
                add_candidate(manifest_opt->layers.audio_path, ModAssetKind::audio_manifest);
            }
        }
        add_candidate(manifest_opt->layers.sprites_path, ModAssetKind::sprite_manifest);
    }

    // Also track well-known convention files if present inside pack_root.
    const std::pair<const char*, ModAssetKind> well_known[] = {
        {"manifest.json", ModAssetKind::manifest},
        {"scripts.json", ModAssetKind::scripts},
        {"triggers.json", ModAssetKind::triggers},
        {"story_pack.json", ModAssetKind::story_pack},
        {"shader_preset.json", ModAssetKind::shader_preset},
        {"roster_override.json", ModAssetKind::roster_override},
        {"rules.json", ModAssetKind::rules},
        {"audio_manifest.json", ModAssetKind::audio_manifest},
        {"audio_pack/audio_manifest.json", ModAssetKind::audio_manifest},
        {"sprite_pack.json", ModAssetKind::sprite_manifest},
        {"sprites.json", ModAssetKind::sprite_manifest},
        {"boss_events.json", ModAssetKind::boss_events}
    };
    for (const auto& entry : well_known) {
        std::error_code ec;
        const auto probe = pack_root / std::filesystem::u8path(entry.first);
        const auto st = std::filesystem::symlink_status(probe, ec);
        if (!ec && st.type() != std::filesystem::file_type::not_found) {
            add_candidate(entry.first, entry.second);
        }
    }
}

bool scan_current_fingerprints(
    const std::filesystem::path& pack_root,
    const std::string& manifest_rel,
    const ValidatedModPackSnapshot* fallback_snapshot,
    std::size_t max_bytes,
    std::vector<ModFileFingerprint>& out_files,
    std::string& out_error) {
    out_files.clear();

    // Try reading manifest.json to discover declared layer paths; if manifest is mid-edit or
    // currently malformed, fall back to last_good manifest paths + well-known files.
    agy::ModPackManifest parsed_manifest{};
    const agy::ModPackManifest* manifest_ptr =
        (fallback_snapshot != nullptr) ? &fallback_snapshot->manifest : nullptr;

    {
        std::vector<std::uint8_t> mbytes;
        ModFileFingerprint mfp{};
        std::string merr;
        if (compute_file_fingerprint(
                pack_root, manifest_rel, ModAssetKind::manifest, false, max_bytes, mfp, &mbytes, merr)) {
            std::string mtext;
            bytes_to_utf8_string(mbytes, mtext);
            agy::ModPackManifest candidate_m{};
            std::string perr;
            if (agy::parse_manifest_json(mtext, candidate_m, perr) &&
                agy::validate_manifest(candidate_m, perr)) {
                parsed_manifest = std::move(candidate_m);
                manifest_ptr = &parsed_manifest;
            }
        }
    }

    std::vector<std::pair<std::string, ModAssetKind>> candidates;
    collect_candidate_paths(pack_root, manifest_rel, manifest_ptr, candidates);

    std::set<std::string> seen;
    for (const auto& [rel, kind] : candidates) {
        if (!seen.insert(rel).second) {
            continue;
        }
        std::vector<std::uint8_t> fbytes;
        ModFileFingerprint fp{};
        std::string ferr;
        if (!compute_file_fingerprint(pack_root, rel, kind, false, max_bytes, fp, &fbytes, ferr)) {
            // Check if this file exists at all as a broken symlink or missing declared file.
            std::error_code ec;
            const auto probe = pack_root / std::filesystem::u8path(rel);
            const auto st = std::filesystem::symlink_status(probe, ec);
            if (!ec && st.type() != std::filesystem::file_type::not_found) {
                out_error = ferr;
                return false;
            }
            continue;
        }
        out_files.push_back(fp);

        // If this is an audio manifest, also track its declared WAV overrides.
        if (kind == ModAssetKind::audio_manifest) {
            try {
                std::string text;
                bytes_to_utf8_string(fbytes, text);
                const ClassicAudioPackManifest audio_m = parse_audio_pack_manifest_json(text);
                const std::filesystem::path rel_parent = std::filesystem::u8path(rel).parent_path();
                for (const auto& ov : audio_m.track_overrides) {
                    const std::string wav_rel = rel_parent.empty()
                        ? ov.relative_path
                        : normalize_rel_path(rel_parent / std::filesystem::u8path(ov.relative_path));
                    if (seen.insert(wav_rel).second) {
                        ModFileFingerprint wfp{};
                        std::string werr;
                        if (compute_file_fingerprint(
                                pack_root, wav_rel, ModAssetKind::audio_asset, false, max_bytes, wfp, nullptr, werr)) {
                            out_files.push_back(std::move(wfp));
                        }
                    }
                }
            } catch (...) {
                // Parse errors are reported during full validation.
            }
        } else if (kind == ModAssetKind::shader_preset) {
            try {
                std::string text;
                bytes_to_utf8_string(fbytes, text);
                if (text.find("\"presets\"") == std::string::npos) {
                    const ClassicShaderPreset sp = parse_classic_shader_preset_json(text);
                    if (sp.id == ClassicShaderPresetId::custom_external &&
                        !sp.external_shader_path.empty() &&
                        seen.insert(sp.external_shader_path).second) {
                        ModFileFingerprint gfp{};
                        std::string gerr;
                        if (compute_file_fingerprint(
                                pack_root, sp.external_shader_path, ModAssetKind::glsl_shader, false, max_bytes, gfp, nullptr, gerr)) {
                            out_files.push_back(std::move(gfp));
                        }
                    }
                } else {
                    const ClassicShaderManifest sm = parse_classic_shader_manifest_json(text);
                    for (const auto& sp : sm.presets) {
                        if (sp.name == sm.active_preset &&
                            sp.id == ClassicShaderPresetId::custom_external &&
                            !sp.external_shader_path.empty() &&
                            seen.insert(sp.external_shader_path).second) {
                            ModFileFingerprint gfp{};
                            std::string gerr;
                            if (compute_file_fingerprint(
                                    pack_root, sp.external_shader_path, ModAssetKind::glsl_shader, false, max_bytes, gfp, nullptr, gerr)) {
                                out_files.push_back(std::move(gfp));
                            }
                            break;
                        }
                    }
                }
            } catch (...) {
                // Parse errors are reported during full validation.
            }
        }
    }

    std::sort(
        out_files.begin(),
        out_files.end(),
        [](const ModFileFingerprint& a, const ModFileFingerprint& b) {
            return a.relative_path < b.relative_path;
        });
    out_error.clear();
    return true;
}

std::vector<ModFileDelta> compute_file_deltas(
    const std::vector<ModFileFingerprint>& old_files,
    const std::vector<ModFileFingerprint>& new_files) {
    std::vector<ModFileDelta> deltas;
    std::size_t i = 0u;
    std::size_t j = 0u;
    while (i < old_files.size() && j < new_files.size()) {
        if (old_files[i].relative_path < new_files[j].relative_path) {
            const auto& o = old_files[i++];
            deltas.push_back(ModFileDelta{
                o.relative_path, o.kind, ModFileDeltaKind::removed,
                o.file_size, 0u, o.fnv1a_hash, 0u, o.affects_rules
            });
        } else if (new_files[j].relative_path < old_files[i].relative_path) {
            const auto& n = new_files[j++];
            deltas.push_back(ModFileDelta{
                n.relative_path, n.kind, ModFileDeltaKind::added,
                0u, n.file_size, 0u, n.fnv1a_hash, n.affects_rules
            });
        } else {
            const auto& o = old_files[i++];
            const auto& n = new_files[j++];
            if (o.file_size != n.file_size || o.fnv1a_hash != n.fnv1a_hash) {
                deltas.push_back(ModFileDelta{
                    n.relative_path, n.kind, ModFileDeltaKind::modified,
                    o.file_size, n.file_size, o.fnv1a_hash, n.fnv1a_hash,
                    o.affects_rules || n.affects_rules
                });
            }
        }
    }
    while (i < old_files.size()) {
        const auto& o = old_files[i++];
        deltas.push_back(ModFileDelta{
            o.relative_path, o.kind, ModFileDeltaKind::removed,
            o.file_size, 0u, o.fnv1a_hash, 0u, o.affects_rules
        });
    }
    while (j < new_files.size()) {
        const auto& n = new_files[j++];
        deltas.push_back(ModFileDelta{
            n.relative_path, n.kind, ModFileDeltaKind::added,
            0u, n.file_size, 0u, n.fnv1a_hash, n.affects_rules
        });
    }
    return deltas;
}

std::shared_ptr<const ValidatedModPackSnapshot> load_and_validate_snapshot(
    const std::filesystem::path& pack_root,
    const std::filesystem::path& manifest_path,
    const std::string& manifest_rel,
    std::size_t max_bytes,
    std::string& out_error) {
    auto snap = std::make_shared<ValidatedModPackSnapshot>();
    snap->pack_root = pack_root;
    snap->manifest_path = manifest_path;

    std::vector<std::uint8_t> bytes;
    ModFileFingerprint mfp{};
    if (!compute_file_fingerprint(
            pack_root, manifest_rel, ModAssetKind::manifest, false, max_bytes, mfp, &bytes, out_error)) {
        return nullptr;
    }

    std::string manifest_text;
    bytes_to_utf8_string(bytes, manifest_text);
    if (!agy::parse_manifest_json(manifest_text, snap->manifest, out_error) ||
        !agy::validate_manifest(snap->manifest, out_error)) {
        out_error = "Invalid mod manifest (" + manifest_rel + "): " + out_error;
        return nullptr;
    }

    std::vector<ModFileFingerprint> tracked;
    tracked.push_back(std::move(mfp));

    const auto track_and_read = [&](
        const std::string& rel,
        ModAssetKind kind,
        bool affects_rules,
        std::string& out_text) -> bool {
        ModFileFingerprint fp{};
        std::vector<std::uint8_t> buf;
        if (!compute_file_fingerprint(pack_root, rel, kind, affects_rules, max_bytes, fp, &buf, out_error)) {
            return false;
        }
        bytes_to_utf8_string(buf, out_text);
        tracked.push_back(std::move(fp));
        return true;
    };

    // 1. Rules layer
    if (!snap->manifest.layers.rules_path.empty()) {
        std::string rules_text;
        if (!track_and_read(snap->manifest.layers.rules_path, ModAssetKind::rules, false, rules_text)) {
            return nullptr;
        }
        const ClassicRulesetParseResult parsed = parse_classic_logic_ruleset_json(rules_text);
        if (!parsed.ok) {
            out_error = "Invalid rules.json: " + parsed.error;
            return nullptr;
        }
        snap->ruleset = parsed.ruleset;
        const bool rules_non_original = !parsed.ruleset.is_original_exact();
        tracked.back().affects_rules = rules_non_original;
        if (rules_non_original) {
            snap->affects_rules = true;
        }
    }

    // 2. Scripts (optional scripts.json in pack_root)
    {
        std::error_code ec;
        const auto scripts_probe = pack_root / "scripts.json";
        const auto st = std::filesystem::symlink_status(scripts_probe, ec);
        if (!ec && st.type() != std::filesystem::file_type::not_found) {
            std::string scripts_text;
            if (!track_and_read("scripts.json", ModAssetKind::scripts, false, scripts_text)) {
                return nullptr;
            }
            agy::ScriptPack pack{};
            agy::ScriptError serr{};
            if (!agy::script_pack_from_json(scripts_text, pack, serr)) {
                out_error = "Invalid scripts.json: " + serr.message;
                return nullptr;
            }
            for (const auto& entry : pack.scripts) {
                agy::ScriptProgram compiled{};
                if (!agy::compile_script(entry.source, pack.variables, compiled, serr) ||
                    !agy::validate_script_bytecode(compiled, serr)) {
                    out_error = "Invalid script '" + entry.id + "': " + serr.message;
                    return nullptr;
                }
            }
            agy::ScriptHookRegistry reg{};
            if (!reg.load(pack, serr)) {
                out_error = "Cannot load script registry: " + serr.message;
                return nullptr;
            }
            const bool scripts_rules = scripts_affect_gameplay_rules(pack);
            tracked.back().affects_rules = scripts_rules;
            if (scripts_rules) {
                snap->affects_rules = true;
            }
            snap->script_fingerprint = reg.fingerprint();
            snap->script_pack = std::move(pack);
            snap->script_registry = std::move(reg);
            snap->has_scripts = true;
        }
    }

    // 2b. Data-driven boss event rules (optional boss_events.json in pack_root)
    {
        std::error_code ec;
        const auto boss_events_probe = pack_root / "boss_events.json";
        const auto st = std::filesystem::symlink_status(boss_events_probe, ec);
        if (!ec && st.type() != std::filesystem::file_type::not_found) {
            std::string be_text;
            if (!track_and_read("boss_events.json", ModAssetKind::boss_events, false, be_text)) {
                return nullptr;
            }
            std::string be_err;
            if (!agy::parse_boss_event_rules_json(
                    be_text,
                    snap->boss_event_rules,
                    snap->boss_event_rule_count,
                    &snap->lighting_schedule,
                    &snap->particle_emitters,
                    &snap->pitch_zones,
                    &snap->boss_scene_summary,
                    be_err)) {
                out_error = "Invalid boss_events.json: " + be_err;
                return nullptr;
            }
            if (snap->boss_scene_summary.has_custom_shader &&
                snap->boss_scene_summary.custom_shader_active) {
                std::string glsl_err;
                if (!validate_sandboxed_glsl_330_fragment_shader(
                        snap->boss_scene_summary.custom_shader_source, glsl_err)) {
                    out_error = "Invalid boss_events.json custom_shader: " + glsl_err;
                    return nullptr;
                }
            }
            snap->has_boss_events = true;
        }
    }

    // 3. Story / dialogue layer
    if (!snap->manifest.layers.dialogue_path.empty()) {
        std::string story_text;
        if (!track_and_read(snap->manifest.layers.dialogue_path, ModAssetKind::story_pack, false, story_text)) {
            return nullptr;
        }
        try {
            auto script = std::make_unique<ClassicStoryScript>(parse_classic_story_script_json(story_text));
            validate_classic_story_script(*script);
            snap->story_script = std::move(*script);
        } catch (const std::exception& ex) {
            out_error = std::string("Invalid story pack: ") + ex.what();
            return nullptr;
        }
    }

    // 4. Event triggers layer
    if (!snap->manifest.layers.events_path.empty()) {
        std::string triggers_text;
        if (!track_and_read(snap->manifest.layers.events_path, ModAssetKind::triggers, false, triggers_text)) {
            return nullptr;
        }
        try {
            auto graph = std::make_unique<ClassicEventTriggerGraph>(parse_trigger_graph_json(triggers_text));
            validate_trigger_graph(*graph);
            const bool trig_rules = triggers_affect_gameplay_rules(*graph);
            tracked.back().affects_rules = trig_rules;
            if (trig_rules) {
                snap->affects_rules = true;
            }
            snap->trigger_graph = std::move(*graph);
        } catch (const std::exception& ex) {
            out_error = std::string("Invalid triggers: ") + ex.what();
            return nullptr;
        }
    }

    // 5. Shader preset / manifest layer
    if (!snap->manifest.layers.shader_path.empty()) {
        std::string shader_text;
        if (!track_and_read(snap->manifest.layers.shader_path, ModAssetKind::shader_preset, false, shader_text)) {
            return nullptr;
        }
        try {
            if (shader_text.find("\"presets\"") != std::string::npos) {
                const ClassicShaderManifest sm = parse_classic_shader_manifest_json(shader_text);
                validate_classic_shader_manifest(sm);
                std::optional<ClassicShaderPreset> chosen;
                for (const auto& candidate : sm.presets) {
                    if (candidate.name == sm.active_preset) {
                        chosen = candidate;
                        break;
                    }
                }
                if (!chosen && !sm.presets.empty()) {
                    chosen = sm.presets.front();
                }
                if (!chosen) {
                    out_error = "Shader manifest contains no presets";
                    return nullptr;
                }
                snap->shader_preset = std::move(*chosen);
            } else {
                ClassicShaderPreset preset = parse_classic_shader_preset_json(shader_text);
                validate_classic_shader_preset(preset);
                snap->shader_preset = std::move(preset);
            }
            if (snap->shader_preset.has_value() &&
                snap->shader_preset->id == ClassicShaderPresetId::custom_external &&
                !snap->shader_preset->external_shader_path.empty()) {
                const std::string& shader_rel = snap->shader_preset->external_shader_path;
                const bool is_glsl =
                    shader_rel.size() >= 5u &&
                    shader_rel.compare(shader_rel.size() - 5u, 5u, ".glsl") == 0;
                if (!is_glsl || snap->shader_preset->shader_language != ClassicShaderLanguage::glsl_330) {
                    out_error = "Custom external shader in HotReloadWatcher must be GLSL 330 (.glsl): " + shader_rel;
                    return nullptr;
                }
                std::string glsl_text;
                if (!track_and_read(shader_rel, ModAssetKind::glsl_shader, false, glsl_text)) {
                    return nullptr;
                }
                std::string sandbox_err;
                if (!validate_sandboxed_glsl_330_fragment_shader(glsl_text, sandbox_err)) {
                    out_error = "Custom GLSL shader rejected by sandbox (" + shader_rel + "): " + sandbox_err;
                    return nullptr;
                }
                snap->custom_glsl_relative_path = shader_rel;
                snap->custom_glsl_source = std::move(glsl_text);
            }
        } catch (const std::exception& ex) {
            out_error = std::string("Invalid shader preset: ") + ex.what();
            return nullptr;
        }
    }

    // 6. Roster override layer
    if (!snap->manifest.layers.roster_path.empty()) {
        std::string roster_text;
        if (!track_and_read(snap->manifest.layers.roster_path, ModAssetKind::roster_override, false, roster_text)) {
            return nullptr;
        }
        auto roster = std::make_unique<ClassicModPackManifest>();
        ClassicModJsonError jerr{};
        if (!try_parse_classic_mod_pack_json(roster_text, *roster, jerr)) {
            out_error = "Invalid roster override: " + jerr.message;
            return nullptr;
        }
        const bool roster_rules = roster_affects_gameplay_rules(*roster);
        tracked.back().affects_rules = roster_rules;
        if (roster_rules) {
            snap->affects_rules = true;
        }
        snap->roster_override = std::move(*roster);
    }

    // 7. Audio layer
    if (!snap->manifest.layers.audio_path.empty()) {
        std::string audio_rel = snap->manifest.layers.audio_path;
        std::error_code ec;
        const auto audio_probe = pack_root / std::filesystem::u8path(audio_rel);
        if (std::filesystem::is_directory(audio_probe, ec)) {
            audio_rel += "/audio_manifest.json";
        }
        if (std::filesystem::exists(pack_root / std::filesystem::u8path(audio_rel), ec)) {
            std::string audio_text;
            if (!track_and_read(audio_rel, ModAssetKind::audio_manifest, false, audio_text)) {
                return nullptr;
            }
            try {
                ClassicAudioPackManifest am = parse_audio_pack_manifest_json(audio_text);
                const std::filesystem::path audio_dir =
                    (pack_root / std::filesystem::u8path(audio_rel)).parent_path();
                const std::filesystem::path rel_parent = std::filesystem::u8path(audio_rel).parent_path();
                for (const auto& ov : am.track_overrides) {
                    const std::filesystem::path wav_abs =
                        resolve_safe_pack_relative_path(audio_dir, ov.relative_path);
                    const std::string wav_rel = rel_parent.empty()
                        ? ov.relative_path
                        : normalize_rel_path(rel_parent / std::filesystem::u8path(ov.relative_path));
                    ModFileFingerprint wfp{};
                    std::vector<std::uint8_t> wbytes;
                    if (!compute_file_fingerprint(
                            pack_root, wav_rel, ModAssetKind::audio_asset, false, max_bytes, wfp, &wbytes, out_error)) {
                        return nullptr;
                    }
                    (void)decode_wav_bytes(wbytes);
                    (void)wav_abs;
                    tracked.push_back(std::move(wfp));
                }
                snap->audio_manifest = std::move(am);
            } catch (const std::exception& ex) {
                out_error = std::string("Invalid audio manifest: ") + ex.what();
                return nullptr;
            }
        }
    }

    // 8. Sprite layer
    if (!snap->manifest.layers.sprites_path.empty()) {
        std::string sprite_text;
        if (!track_and_read(snap->manifest.layers.sprites_path, ModAssetKind::sprite_manifest, false, sprite_text)) {
            return nullptr;
        }
        try {
            const std::filesystem::path sprite_dir =
                (pack_root / std::filesystem::u8path(snap->manifest.layers.sprites_path)).parent_path();
            auto sm = std::make_unique<ClassicSpritePackManifest>(
                parse_sprite_pack_manifest_json(sprite_text, sprite_dir));
            snap->sprite_manifest = std::move(*sm);
        } catch (const std::exception& ex) {
            out_error = std::string("Invalid sprite manifest: ") + ex.what();
            return nullptr;
        }
    }

    std::sort(
        tracked.begin(),
        tracked.end(),
        [](const ModFileFingerprint& a, const ModFileFingerprint& b) {
            return a.relative_path < b.relative_path;
        });
    snap->batch_hash = compute_batch_hash(tracked);
    snap->tracked_files = std::move(tracked);
    out_error.clear();
    return snap;
}

bool deltas_affect_rules(
    const std::vector<ModFileDelta>& deltas,
    const ValidatedModPackSnapshot* prev,
    const ValidatedModPackSnapshot* cand) noexcept {
    if (cand != nullptr && cand->affects_rules) {
        for (const auto& d : deltas) {
            if (d.kind == ModAssetKind::rules ||
                d.kind == ModAssetKind::scripts ||
                d.kind == ModAssetKind::triggers ||
                d.kind == ModAssetKind::roster_override ||
                d.kind == ModAssetKind::manifest) {
                return true;
            }
        }
    }
    for (const auto& d : deltas) {
        if (d.affects_rules) {
            return true;
        }
        if (d.kind == ModAssetKind::rules) {
            if (prev == nullptr || cand == nullptr || prev->ruleset != cand->ruleset) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

std::uint64_t fnv1a_64_bytes(
    const void* data,
    std::size_t size,
    std::uint64_t seed) noexcept {
    std::uint64_t hash = seed;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0u; i < size; ++i) {
        hash ^= static_cast<std::uint64_t>(bytes[i]);
        hash *= kFnv1aPrime64;
    }
    return hash;
}

std::string format_fnv1a_hex(std::uint64_t hash) {
    char buf[20];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(hash));
    return std::string(buf);
}

std::string_view mod_asset_kind_name(ModAssetKind kind) noexcept {
    switch (kind) {
        case ModAssetKind::manifest: return "manifest";
        case ModAssetKind::scripts: return "scripts";
        case ModAssetKind::triggers: return "triggers";
        case ModAssetKind::story_pack: return "story_pack";
        case ModAssetKind::shader_preset: return "shader_preset";
        case ModAssetKind::roster_override: return "roster_override";
        case ModAssetKind::rules: return "rules";
        case ModAssetKind::audio_manifest: return "audio_manifest";
        case ModAssetKind::sprite_manifest: return "sprite_manifest";
        case ModAssetKind::audio_asset: return "audio_asset";
        case ModAssetKind::sprite_asset: return "sprite_asset";
        case ModAssetKind::glsl_shader: return "glsl_shader";
        case ModAssetKind::boss_events: return "boss_events";
    }
    return "manifest";
}

std::string_view mod_file_delta_kind_name(ModFileDeltaKind kind) noexcept {
    switch (kind) {
        case ModFileDeltaKind::added: return "added";
        case ModFileDeltaKind::modified: return "modified";
        case ModFileDeltaKind::removed: return "removed";
    }
    return "modified";
}

std::uint64_t HotReloadWatcher::steady_clock_ms() noexcept {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
    return ms >= 0 ? static_cast<std::uint64_t>(ms) : 0u;
}

HotReloadWatcher::HotReloadWatcher(const HotReloadWatcherConfig& config)
    : config_(config) {}

bool HotReloadWatcher::attach(
    const std::filesystem::path& path_or_dir,
    std::string& out_error,
    std::uint64_t now_ms,
    bool enforce_original_rules_lock) {
    std::filesystem::path root;
    std::filesystem::path manifest_path;
    std::string manifest_rel;
    if (!resolve_pack_entry_paths(path_or_dir, root, manifest_path, manifest_rel, out_error)) {
        return false;
    }

    auto candidate = load_and_validate_snapshot(
        root, manifest_path, manifest_rel, config_.max_tracked_file_bytes, out_error);
    if (!candidate) {
        return false;
    }
    if (enforce_original_rules_lock && candidate->affects_rules) {
        out_error = "Mod pack affects gameplay rules and is locked out in Classic Original mode";
        return false;
    }

    pack_root_ = std::move(root);
    attached_target_ = path_or_dir;
    last_good_ = std::move(candidate);
    ++generation_;
    poll_count_ = 0u;
    reload_count_ = 0u;
    last_error_.clear();
    pending_dirty_ = false;
    pending_batch_hash_ = 0u;
    pending_last_change_ms_ = now_ms;
    has_failed_batch_ = false;
    last_failed_batch_hash_ = 0u;
    last_poll_ms_ = now_ms;
    has_last_poll_ms_ = true;
    out_error.clear();
    return true;
}

void HotReloadWatcher::detach() noexcept {
    pack_root_.clear();
    attached_target_.clear();
    last_good_.reset();
    generation_ = 0u;
    rollback_count_ = 0u;
    dry_run_passed_count_ = 0u;
    dry_run_rejected_count_ = 0u;
    poll_count_ = 0u;
    reload_count_ = 0u;
    last_error_.clear();
    pending_dirty_ = false;
    pending_batch_hash_ = 0u;
    pending_last_change_ms_ = 0u;
    has_failed_batch_ = false;
    last_failed_batch_hash_ = 0u;
    last_poll_ms_ = 0u;
    has_last_poll_ms_ = false;
}

HotReloadResult HotReloadWatcher::poll(
    std::uint64_t now_ms,
    bool force,
    bool original_rules_locked) {
    return poll_internal(now_ms, force, force, original_rules_locked);
}

HotReloadResult HotReloadWatcher::poll_internal(
    std::uint64_t now_ms,
    bool force,
    bool bypass_debounce,
    bool original_rules_locked) {
    HotReloadResult result{};
    if (!last_good_) {
        result.ok = false;
        result.error = "No mod pack attached to HotReloadWatcher";
        return result;
    }

    last_poll_ms_ = now_ms;
    has_last_poll_ms_ = true;
    ++poll_count_;

    result.generation = generation_;
    result.pack_id = last_good_->manifest.pack_id;
    result.pack_root = pack_root_.u8string();

    const std::string manifest_rel = last_good_->manifest_path.filename().u8string();
    std::vector<ModFileFingerprint> current_files;
    std::string scan_error;
    if (!scan_current_fingerprints(
            pack_root_, manifest_rel, last_good_.get(), config_.max_tracked_file_bytes,
            current_files, scan_error)) {
        ++rollback_count_;
        last_error_ = scan_error;
        result.ok = false;
        result.rolled_back = true;
        result.error = scan_error;
        return result;
    }

    std::vector<ModFileDelta> deltas = compute_file_deltas(last_good_->tracked_files, current_files);
    const std::uint64_t batch_hash = compute_batch_hash(current_files);

    if (deltas.empty()) {
        pending_dirty_ = false;
        has_failed_batch_ = false;
        if (!force) {
            result.ok = true;
            return result;
        }
    }

    if (!force && has_failed_batch_ && batch_hash == last_failed_batch_hash_) {
        result.ok = false;
        result.rolled_back = true;
        result.error = last_error_;
        result.deltas = std::move(deltas);
        return result;
    }

    if (!bypass_debounce && !force && config_.debounce_ms > 0u && !deltas.empty()) {
        if (!pending_dirty_ || batch_hash != pending_batch_hash_) {
            pending_dirty_ = true;
            pending_batch_hash_ = batch_hash;
            pending_last_change_ms_ = now_ms;
            result.ok = true;
            result.debouncing = true;
            result.deltas = std::move(deltas);
            return result;
        }
        if (now_ms < pending_last_change_ms_ ||
            (now_ms - pending_last_change_ms_) < config_.debounce_ms) {
            result.ok = true;
            result.debouncing = true;
            result.deltas = std::move(deltas);
            return result;
        }
    }

    pending_dirty_ = false;

    // Check if any touched file is intrinsically a rules/gameplay file before or after validation.
    std::string val_error;
    auto candidate = load_and_validate_snapshot(
        pack_root_, last_good_->manifest_path, manifest_rel,
        config_.max_tracked_file_bytes, val_error);

    if (!candidate) {
        // If Original rules are locked and the broken file is explicitly rules.json, mark affects_rules.
        bool touched_rules = false;
        for (const auto& d : deltas) {
            if (d.kind == ModAssetKind::rules) {
                touched_rules = true;
                break;
            }
        }
        if (original_rules_locked && touched_rules) {
            result.ok = false;
            result.locked_out = true;
            result.affects_rules = true;
            result.error = "Mod rules reload locked out in Classic Original mode";
            result.deltas = std::move(deltas);
            return result;
        }
        ++rollback_count_;
        last_error_ = val_error;
        last_failed_batch_hash_ = batch_hash;
        has_failed_batch_ = true;
        result.ok = false;
        result.rolled_back = true;
        result.error = val_error;
        result.deltas = std::move(deltas);
        return result;
    }

    const bool affects_rules = deltas.empty()
        ? candidate->affects_rules
        : deltas_affect_rules(deltas, last_good_.get(), candidate.get());
    result.affects_rules = affects_rules;

    if (original_rules_locked && affects_rules) {
        result.ok = false;
        result.locked_out = true;
        result.error = "Mod reload affects gameplay rules and is locked out in Classic Original mode";
        result.deltas = std::move(deltas);
        return result;
    }

    // Atomic commit: swap in validated snapshot and clear failed-batch marker.
    last_good_ = std::move(candidate);
    ++generation_;
    ++reload_count_;
    last_error_.clear();
    has_failed_batch_ = false;
    last_failed_batch_hash_ = 0u;

    result.ok = true;
    result.reloaded = true;
    result.rolled_back = false;
    result.generation = generation_;
    result.pack_id = last_good_->manifest.pack_id;
    result.deltas = std::move(deltas);
    return result;
}

HotReloadResult HotReloadWatcher::poll_steady(bool force, bool original_rules_locked) {
    return poll(steady_clock_ms(), force, original_rules_locked);
}

bool HotReloadWatcher::poll_if_due(
    std::uint64_t now_ms,
    std::uint64_t poll_interval_ms,
    bool force,
    bool original_rules_locked,
    HotReloadResult* out_result) {
    if (!last_good_) {
        if (out_result != nullptr) {
            *out_result = HotReloadResult{};
            out_result->ok = false;
            out_result->error = "No mod pack attached to HotReloadWatcher";
        }
        return false;
    }

    if (!force && !pending_dirty_ && has_last_poll_ms_ && poll_interval_ms > 0u &&
        now_ms >= last_poll_ms_ && (now_ms - last_poll_ms_) < poll_interval_ms) {
        return false;
    }

    HotReloadResult res = poll(now_ms, force, original_rules_locked);
    if (out_result != nullptr) {
        *out_result = std::move(res);
    }
    return true;
}

HotReloadResult HotReloadWatcher::reload_now(
    const std::optional<std::filesystem::path>& path_override,
    bool force,
    bool original_rules_locked,
    std::uint64_t now_ms) {
    if (!path_override.has_value() || path_override->empty()) {
        if (!last_good_) {
            HotReloadResult res{};
            res.ok = false;
            res.error = "No active mod pack attached";
            return res;
        }
        return poll_internal(now_ms, force, true, original_rules_locked);
    }

    std::filesystem::path root;
    std::filesystem::path manifest_path;
    std::string manifest_rel;
    std::string resolve_err;
    if (!resolve_pack_entry_paths(*path_override, root, manifest_path, manifest_rel, resolve_err)) {
        HotReloadResult res{};
        res.ok = false;
        res.rolled_back = static_cast<bool>(last_good_);
        if (last_good_) {
            ++rollback_count_;
            last_error_ = resolve_err;
            res.generation = generation_;
            res.pack_id = last_good_->manifest.pack_id;
            res.pack_root = pack_root_.u8string();
        }
        res.error = resolve_err;
        return res;
    }

    // If path_override points to the already-attached pack root, poll it immediately.
    if (last_good_ && root == pack_root_ &&
        manifest_path.filename() == last_good_->manifest_path.filename()) {
        return poll_internal(now_ms, force, true, original_rules_locked);
    }

    // Otherwise validate the new mod pack atomically before replacing last_good_.
    std::string val_error;
    auto candidate = load_and_validate_snapshot(
        root, manifest_path, manifest_rel, config_.max_tracked_file_bytes, val_error);

    if (!candidate) {
        HotReloadResult res{};
        res.ok = false;
        res.rolled_back = static_cast<bool>(last_good_);
        if (last_good_) {
            ++rollback_count_;
            last_error_ = val_error;
            res.generation = generation_;
            res.pack_id = last_good_->manifest.pack_id;
            res.pack_root = pack_root_.u8string();
        } else {
            last_error_ = val_error;
        }
        res.error = val_error;
        return res;
    }

    std::vector<ModFileDelta> deltas;
    if (last_good_) {
        deltas = compute_file_deltas(last_good_->tracked_files, candidate->tracked_files);
    } else {
        for (const auto& f : candidate->tracked_files) {
            deltas.push_back(ModFileDelta{
                f.relative_path, f.kind, ModFileDeltaKind::added,
                0u, f.file_size, 0u, f.fnv1a_hash, f.affects_rules
            });
        }
    }

    const bool affects_rules = candidate->affects_rules;
    if (original_rules_locked && affects_rules) {
        HotReloadResult res{};
        res.ok = false;
        res.locked_out = true;
        res.affects_rules = true;
        res.generation = generation_;
        res.pack_id = candidate->manifest.pack_id;
        res.pack_root = root.u8string();
        res.error = "Mod reload affects gameplay rules and is locked out in Classic Original mode";
        res.deltas = std::move(deltas);
        return res;
    }

    (void)force;
    pack_root_ = std::move(root);
    attached_target_ = *path_override;
    last_good_ = std::move(candidate);
    ++generation_;
    ++reload_count_;
    last_error_.clear();
    pending_dirty_ = false;
    pending_batch_hash_ = 0u;
    pending_last_change_ms_ = now_ms;
    has_failed_batch_ = false;
    last_failed_batch_hash_ = 0u;
    last_poll_ms_ = now_ms;
    has_last_poll_ms_ = true;

    HotReloadResult res{};
    res.ok = true;
    res.reloaded = true;
    res.rolled_back = false;
    res.affects_rules = affects_rules;
    res.generation = generation_;
    res.pack_id = last_good_->manifest.pack_id;
    res.pack_root = pack_root_.u8string();
    res.deltas = std::move(deltas);
    return res;
}

HotReloadResult HotReloadWatcher::validate_pack_dry_run(
    const std::optional<std::filesystem::path>& path_override,
    bool original_rules_locked) const {
    HotReloadResult res{};
    res.generation = generation_;

    std::filesystem::path target;
    if (path_override.has_value() && !path_override->empty()) {
        target = *path_override;
    } else if (last_good_) {
        target = last_good_->manifest_path;
    } else {
        ++dry_run_rejected_count_;
        res.ok = false;
        res.error = "No active mod pack attached";
        return res;
    }

    std::filesystem::path root;
    std::filesystem::path manifest_path;
    std::string manifest_rel;
    std::string resolve_err;
    if (!resolve_pack_entry_paths(target, root, manifest_path, manifest_rel, resolve_err)) {
        ++dry_run_rejected_count_;
        res.ok = false;
        res.error = resolve_err;
        if (last_good_) {
            res.pack_id = last_good_->manifest.pack_id;
            res.pack_root = pack_root_.u8string();
        }
        return res;
    }

    std::string val_error;
    auto candidate = load_and_validate_snapshot(
        root, manifest_path, manifest_rel, config_.max_tracked_file_bytes, val_error);
    if (!candidate) {
        ++dry_run_rejected_count_;
        res.ok = false;
        res.error = val_error;
        if (last_good_) {
            res.pack_id = last_good_->manifest.pack_id;
            res.pack_root = pack_root_.u8string();
        }
        return res;
    }

    std::vector<ModFileDelta> deltas;
    if (last_good_ && root == pack_root_) {
        deltas = compute_file_deltas(last_good_->tracked_files, candidate->tracked_files);
    } else {
        for (const auto& f : candidate->tracked_files) {
            deltas.push_back(ModFileDelta{
                f.relative_path, f.kind, ModFileDeltaKind::added,
                0u, f.file_size, 0u, f.fnv1a_hash, f.affects_rules
            });
        }
    }

    const bool affects_rules =
        (last_good_ && root == pack_root_ && !deltas.empty())
            ? deltas_affect_rules(deltas, last_good_.get(), candidate.get())
            : candidate->affects_rules;
    res.affects_rules = affects_rules;
    res.pack_id = candidate->manifest.pack_id;
    res.pack_root = root.u8string();
    res.deltas = std::move(deltas);

    if (original_rules_locked && affects_rules) {
        ++dry_run_rejected_count_;
        res.ok = false;
        res.locked_out = true;
        res.error = "Mod reload affects gameplay rules and is locked out in Classic Original mode";
        return res;
    }

    ++dry_run_passed_count_;
    res.ok = true;
    res.reloaded = false;
    res.rolled_back = false;
    return res;
}

HotReloadStatus HotReloadWatcher::status() const {
    HotReloadStatus st{};
    st.attached = static_cast<bool>(last_good_);
    st.pack_root = pack_root_.u8string();
    st.generation = generation_;
    st.rollback_count = rollback_count_;
    st.dry_run_passed_count = dry_run_passed_count_;
    st.dry_run_rejected_count = dry_run_rejected_count_;
    st.poll_count = poll_count_;
    st.reload_count = reload_count_;
    st.last_error = last_error_;
    if (last_good_) {
        st.pack_id = last_good_->manifest.pack_id;
        st.last_batch_hash = last_good_->batch_hash;
        st.tracked_file_count = last_good_->tracked_files.size();
    }
    return st;
}

std::vector<DiscoveredModShaderEntry> discover_validated_mod_shaders(
    const std::filesystem::path& pack_root,
    std::size_t max_bytes) {
    std::vector<DiscoveredModShaderEntry> results;
    std::error_code ec;
    const std::filesystem::file_status root_st = std::filesystem::symlink_status(pack_root, ec);
    if (ec || root_st.type() == std::filesystem::file_type::symlink ||
        !std::filesystem::is_directory(root_st)) {
        return results;
    }
    const std::filesystem::path shaders_dir = pack_root / "shaders";
    const std::filesystem::file_status dir_st = std::filesystem::symlink_status(shaders_dir, ec);
    if (ec || dir_st.type() == std::filesystem::file_type::symlink ||
        !std::filesystem::is_directory(dir_st)) {
        return results;
    }

    const std::filesystem::directory_iterator it_begin(shaders_dir, ec);
    if (ec) {
        return results;
    }
    for (std::filesystem::directory_iterator it = it_begin;
         it != std::filesystem::directory_iterator();
         it.increment(ec)) {
        if (ec) {
            break;
        }
        const std::filesystem::directory_entry& entry = *it;
        const std::filesystem::path entry_path = entry.path();
        const std::string filename = entry_path.filename().u8string();
        if (filename.size() <= 5u ||
            filename.compare(filename.size() - 5u, 5u, ".glsl") != 0) {
            continue;
        }
        const std::filesystem::file_status est = std::filesystem::symlink_status(entry_path, ec);
        if (!ec && std::filesystem::is_directory(est)) {
            continue;
        }
        DiscoveredModShaderEntry item{};
        item.name = filename.substr(0u, filename.size() - 5u);
        item.path = "shaders/" + filename;

        std::string rel_err;
        if (!agy::validate_relative_mod_path(item.path, false, rel_err)) {
            item.valid = false;
            item.error = std::move(rel_err);
            results.push_back(std::move(item));
            continue;
        }
        if (ec || est.type() == std::filesystem::file_type::symlink) {
            item.valid = false;
            item.error = "Symlinks are not allowed in mod pack shaders/";
            results.push_back(std::move(item));
            continue;
        }

        std::vector<std::uint8_t> bytes;
        std::uint64_t mtime_ns = 0u;
        std::uint64_t fsize = 0u;
        std::string io_err;
        if (!read_file_bytes_bounded(entry_path, max_bytes, bytes, mtime_ns, fsize, io_err)) {
            item.valid = false;
            item.error = std::move(io_err);
            results.push_back(std::move(item));
            continue;
        }
        std::string glsl_src;
        bytes_to_utf8_string(bytes, glsl_src);
        std::string sandbox_err;
        if (!validate_sandboxed_glsl_330_fragment_shader(glsl_src, sandbox_err)) {
            item.valid = false;
            item.error = std::move(sandbox_err);
        } else {
            item.valid = true;
        }
        results.push_back(std::move(item));
    }

    std::sort(results.begin(), results.end(),
        [](const DiscoveredModShaderEntry& a, const DiscoveredModShaderEntry& b) {
            return a.path < b.path;
        });
    return results;
}

bool load_validated_mod_shader_by_name(
    const std::filesystem::path& pack_root,
    std::string_view shader_name,
    std::string& out_relative_path,
    std::string& out_source,
    std::string& out_error,
    std::size_t max_bytes) {
    if (shader_name.empty() || shader_name.size() > 128u ||
        shader_name.find('/') != std::string_view::npos ||
        shader_name.find('\\') != std::string_view::npos ||
        shader_name.find("..") != std::string_view::npos) {
        out_error = "Invalid mod shader name";
        return false;
    }
    for (const char ch : shader_name) {
        if (static_cast<unsigned char>(ch) < 0x20u) {
            out_error = "Mod shader name contains control characters";
            return false;
        }
    }
    std::string_view stem = shader_name;
    if (stem.size() > 5u && stem.compare(stem.size() - 5u, 5u, ".glsl") == 0) {
        stem.remove_suffix(5u);
    }
    if (stem.empty()) {
        out_error = "Invalid mod shader name";
        return false;
    }

    const std::vector<DiscoveredModShaderEntry> shaders =
        discover_validated_mod_shaders(pack_root, max_bytes);
    for (const DiscoveredModShaderEntry& entry : shaders) {
        if (entry.name == stem) {
            if (!entry.valid) {
                out_error = entry.error.empty()
                    ? ("Mod shader failed validation: " + entry.path)
                    : entry.error;
                return false;
            }
            std::vector<std::uint8_t> bytes;
            std::uint64_t mtime_ns = 0u;
            std::uint64_t fsize = 0u;
            std::string io_err;
            if (!read_file_bytes_bounded(
                    pack_root / std::filesystem::u8path(entry.path),
                    max_bytes,
                    bytes,
                    mtime_ns,
                    fsize,
                    io_err)) {
                out_error = io_err;
                return false;
            }
            std::string src;
            bytes_to_utf8_string(bytes, src);
            std::string sandbox_err;
            if (!validate_sandboxed_glsl_330_fragment_shader(src, sandbox_err)) {
                out_error = sandbox_err;
                return false;
            }
            out_relative_path = entry.path;
            out_source = std::move(src);
            out_error.clear();
            return true;
        }
    }
    out_error = "Mod shader not found in pack shaders/: " + std::string(shader_name);
    return false;
}

} // namespace captain
